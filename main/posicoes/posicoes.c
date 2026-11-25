#include "posicoes/posicoes.h"
#include "bracos/bracos.h"
#include <nvs.h>
#include <freertos/semphr.h>

static const char *TAG = "posicoes";

#define NAMESPACE "poses"
#define VERSAO    1
#define NAO       ANGULO_NAO_USADO

typedef struct {
  NomePose nome;
  uint8_t garra;    // 1: pose de garra
  uint8_t fabrica;  // 1: pose de fabrica (nunca apagada)
  int16_t a[4];     // base, ombro, cotovelo, garra
} Entrada;

// Gravada inteira na NVS, uma por braco (chave "b0", "b1").
typedef struct {
  uint16_t versao;
  uint16_t tamanhoEntrada;
  uint16_t total;
  Entrada e[POSES_MAX_POR_BRACO];
} Biblioteca;

#define LOCAL(n, b, o, c) {n, 0, 1, {b, o, c, NAO}}
#define GARRA_(n, g)      {n, 1, 1, {NAO, NAO, NAO, g}}

// Valores de fabrica: usados quando a NVS ainda nao tem a pose.
static const Entrada FABRICA_B1[] = {
  LOCAL(POSE_REPOUSO, 90, 120, 90),
  GARRA_(POSE_GARRA_ABERTA, 20),
  GARRA_(POSE_GARRA_FECHADA, 90),
  LOCAL("acima_cubo", 0, 120, 90),
  LOCAL("descer_para_cubo", 0, 75, 90),
  LOCAL("pega_cubo", 0, 75, 110),
  LOCAL("acima_esteira", 85, 130, 115),
  LOCAL("entrega_esteira", 85, 100, 115),
};
static const Entrada FABRICA_B2[] = {
  LOCAL(POSE_REPOUSO, 90, 150, 50),
  GARRA_(POSE_GARRA_ABERTA, 110),
  GARRA_(POSE_GARRA_FECHADA, 90),
  LOCAL("para_esteira", 90, 150, 50),
  LOCAL("pega_cubo_esteira", 90, 135, 90),
  LOCAL("acima_esteira", 90, 150, 90),
  LOCAL("entrega_saida", 180, 130, 120),
};
static const struct { const Entrada *e; size_t n; } FABRICA[2] = {
  {FABRICA_B1, sizeof(FABRICA_B1) / sizeof(FABRICA_B1[0])},
  {FABRICA_B2, sizeof(FABRICA_B2) / sizeof(FABRICA_B2[0])},
};

// Formato anterior (uma chave "b<braco>.<sufixo>" por pose): importado uma vez.
static const struct { const char *sufixo; const char *nome; } FORMATO_ANTIGO[] = {
  {"repouso", POSE_REPOUSO}, {"g_aberta", POSE_GARRA_ABERTA}, {"g_fechada", POSE_GARRA_FECHADA},
  {"acima_cubo", "acima_cubo"}, {"desce_cubo", "descer_para_cubo"}, {"pega_cubo", "pega_cubo"},
  {"acima_est", "acima_esteira"}, {"entrega_est", "entrega_esteira"}, {"para_est", "para_esteira"},
  {"pega_est", "pega_cubo_esteira"}, {"saida", "entrega_saida"},
};

static Biblioteca bib[2];
static SemaphoreHandle_t trava = NULL;

bool posicoes_nome_valido(const char *nome) {
  if (nome == NULL) return false;
  const size_t n = strlen(nome);
  if (n == 0 || n > NOME_POSE_MAX) return false;
  for (size_t i = 0; i < n; ++i) {
    const char c = nome[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
  }
  return true;
}

static bool bracoValido(uint8_t braco) {
  return braco < 2 && braco < bracos_ativos();
}

// Indice da pose na biblioteca do braco, ou -1. Chamar com a trava.
static int procurar(uint8_t braco, const char *nome) {
  if (!bracoValido(braco) || nome == NULL) return -1;
  for (int i = 0; i < bib[braco].total; ++i) {
    if (strcmp(bib[braco].e[i].nome, nome) == 0) return i;
  }
  return -1;
}

static bool angulosValidos(uint8_t braco, const Entrada *e) {
  if (e->garra) return bracos_angulo_valido(braco, EIXO_GARRA, e->a[3]);
  return bracos_angulo_valido(braco, 0, e->a[0]) &&
         bracos_angulo_valido(braco, 1, e->a[1]) &&
         bracos_angulo_valido(braco, 2, e->a[2]);
}

// Copia so os eixos que a pose usa.
static void aplicar(Entrada *e, const Pose *p) {
  if (e->garra) {
    e->a[0] = e->a[1] = e->a[2] = NAO;
    e->a[3] = p->garra;
  } else {
    e->a[0] = p->base;
    e->a[1] = p->ombro;
    e->a[2] = p->cotovelo;
    e->a[3] = NAO;
  }
}

static esp_err_t gravar(uint8_t braco, const Biblioteca *b) {
  char chave[8];
  snprintf(chave, sizeof(chave), "b%u", braco);
  nvs_handle_t h;
  esp_err_t erro = nvs_open(NAMESPACE, NVS_READWRITE, &h);
  if (erro != ESP_OK) return erro;
  erro = nvs_set_blob(h, chave, b, sizeof(*b));
  if (erro == ESP_OK) erro = nvs_commit(h);
  nvs_close(h);
  if (erro != ESP_OK) ESP_LOGE(TAG, "Falha ao gravar as poses do braco %u: %s", braco, esp_err_to_name(erro));
  return erro;
}

static void carregarFabrica(uint8_t braco, Biblioteca *b) {
  memset(b, 0, sizeof(*b));
  b->versao = VERSAO;
  b->tamanhoEntrada = sizeof(Entrada);
  b->total = FABRICA[braco].n;
  memcpy(b->e, FABRICA[braco].e, FABRICA[braco].n * sizeof(Entrada));
}

// Le o formato anterior, se existir, e apaga as chaves antigas.
static unsigned importarAntigas(nvs_handle_t h, uint8_t braco, Biblioteca *b) {
  unsigned importadas = 0;
  for (size_t i = 0; i < sizeof(FORMATO_ANTIGO) / sizeof(FORMATO_ANTIGO[0]); ++i) {
    char chave[16];
    snprintf(chave, sizeof(chave), "b%u.%s", braco, FORMATO_ANTIGO[i].sufixo);
    int16_t a[4];
    size_t tamanho = sizeof(a);
    if (nvs_get_blob(h, chave, a, &tamanho) != ESP_OK) continue;
    nvs_erase_key(h, chave);
    for (int j = 0; j < b->total; ++j) {
      Entrada *e = &b->e[j];
      if (tamanho != sizeof(a) || strcmp(e->nome, FORMATO_ANTIGO[i].nome) != 0) continue;
      Entrada nova = *e;
      aplicar(&nova, &(Pose){a[0], a[1], a[2], a[3]});
      if (angulosValidos(braco, &nova)) {
        *e = nova;
        ++importadas;
      }
    }
  }
  return importadas;
}

// Biblioteca lida da NVS: descarta entradas invalidas e repoe poses de
// fabrica que faltarem (ex.: pose de fabrica nova numa versao do firmware).
static void sanear(uint8_t braco, Biblioteca *b) {
  Biblioteca limpa;
  carregarFabrica(braco, &limpa);
  for (int i = 0; i < b->total && i < POSES_MAX_POR_BRACO; ++i) {
    Entrada e = b->e[i];
    e.nome[NOME_POSE_MAX] = '\0';
    if (!posicoes_nome_valido(e.nome) || !angulosValidos(braco, &e)) {
      ESP_LOGW(TAG, "Braco %u: pose \"%s\" invalida na NVS, ignorada.", braco, e.nome);
      continue;
    }
    int j = -1;
    for (int k = 0; k < limpa.total; ++k) {
      if (strcmp(limpa.e[k].nome, e.nome) == 0) j = k;
    }
    if (j >= 0) {
      // Pose de fabrica: mantem o tipo de fabrica, usa os angulos gravados.
      if (limpa.e[j].garra == e.garra) memcpy(limpa.e[j].a, e.a, sizeof(e.a));
    } else if (limpa.total < POSES_MAX_POR_BRACO) {
      e.fabrica = 0;
      e.garra = 0;  // Poses criadas sao sempre de local.
      limpa.e[limpa.total++] = e;
    }
  }
  *b = limpa;
}

esp_err_t posicoes_init(void) {
  if (trava != NULL) return ESP_ERR_INVALID_STATE;
  trava = xSemaphoreCreateMutex();
  if (trava == NULL) return ESP_ERR_NO_MEM;

  nvs_handle_t h;
  const esp_err_t aberta = nvs_open(NAMESPACE, NVS_READWRITE, &h);
  for (uint8_t b = 0; b < 2; ++b) {
    Biblioteca *lib = &bib[b];
    char chave[8];
    snprintf(chave, sizeof(chave), "b%u", b);
    size_t tamanho = sizeof(*lib);
    const bool lida = aberta == ESP_OK && nvs_get_blob(h, chave, lib, &tamanho) == ESP_OK &&
                      tamanho == sizeof(*lib) && lib->versao == VERSAO &&
                      lib->tamanhoEntrada == sizeof(Entrada);
    if (lida) {
      sanear(b, lib);
      ESP_LOGI(TAG, "Braco %u: %u poses carregadas da NVS.", b, lib->total);
      continue;
    }
    carregarFabrica(b, lib);
    if (aberta != ESP_OK) continue;
    const unsigned importadas = importarAntigas(h, b, lib);
    if (importadas > 0) {
      ESP_LOGI(TAG, "Braco %u: %u poses importadas do formato anterior.", b, importadas);
      gravar(b, lib);
    } else {
      ESP_LOGI(TAG, "Braco %u: poses de fabrica.", b);
    }
  }
  if (aberta == ESP_OK) {
    nvs_commit(h);
    nvs_close(h);
  }
  return ESP_OK;
}

esp_err_t set_position(uint8_t braco, const char *pose, const Pose *angulos) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (!bracoValido(braco) || angulos == NULL) return ESP_ERR_INVALID_ARG;
  xSemaphoreTake(trava, portMAX_DELAY);
  esp_err_t erro = ESP_OK;
  const int i = procurar(braco, pose);
  if (i < 0) {
    erro = ESP_ERR_NOT_FOUND;
  } else {
    Entrada nova = bib[braco].e[i];
    aplicar(&nova, angulos);
    if (!angulosValidos(braco, &nova)) {
      erro = ESP_ERR_INVALID_ARG;
    } else {
      // Grava uma copia: se a NVS falhar, a pose anterior continua valendo.
      static Biblioteca copia;
      copia = bib[braco];
      copia.e[i] = nova;
      erro = gravar(braco, &copia);
      if (erro == ESP_OK) bib[braco] = copia;
    }
  }
  xSemaphoreGive(trava);
  return erro;
}

esp_err_t posicoes_ler(uint8_t braco, const char *pose, Pose *angulos) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (angulos == NULL) return ESP_ERR_INVALID_ARG;
  xSemaphoreTake(trava, portMAX_DELAY);
  const int i = procurar(braco, pose);
  if (i >= 0) {
    const int16_t *a = bib[braco].e[i].a;
    *angulos = (Pose){a[0], a[1], a[2], a[3]};
  }
  xSemaphoreGive(trava);
  return i >= 0 ? ESP_OK : ESP_ERR_NOT_FOUND;
}

bool posicoes_existe(uint8_t braco, const char *pose) {
  if (trava == NULL) return false;
  xSemaphoreTake(trava, portMAX_DELAY);
  const bool existe = procurar(braco, pose) >= 0;
  xSemaphoreGive(trava);
  return existe;
}

bool posicoes_eh_garra(uint8_t braco, const char *pose) {
  if (trava == NULL) return false;
  xSemaphoreTake(trava, portMAX_DELAY);
  const int i = procurar(braco, pose);
  const bool garra = i >= 0 && bib[braco].e[i].garra;
  xSemaphoreGive(trava);
  return garra;
}

esp_err_t posicoes_criar(uint8_t braco, const char *pose, const Pose *angulos) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (!bracoValido(braco) || angulos == NULL || !posicoes_nome_valido(pose)) return ESP_ERR_INVALID_ARG;
  Entrada nova = {0};
  strlcpy(nova.nome, pose, sizeof(nova.nome));
  aplicar(&nova, angulos);
  if (!angulosValidos(braco, &nova)) return ESP_ERR_INVALID_ARG;

  xSemaphoreTake(trava, portMAX_DELAY);
  esp_err_t erro;
  if (procurar(braco, pose) >= 0) {
    erro = ESP_ERR_INVALID_STATE;
  } else if (bib[braco].total >= POSES_MAX_POR_BRACO) {
    erro = ESP_ERR_NO_MEM;
  } else {
    static Biblioteca copia;
    copia = bib[braco];
    copia.e[copia.total++] = nova;
    erro = gravar(braco, &copia);
    if (erro == ESP_OK) bib[braco] = copia;
  }
  xSemaphoreGive(trava);
  return erro;
}

esp_err_t posicoes_remover_nao_usadas(bool (*usada)(uint8_t braco, const char *pose)) {
  if (trava == NULL || usada == NULL) return ESP_ERR_INVALID_STATE;
  esp_err_t resultado = ESP_OK;
  xSemaphoreTake(trava, portMAX_DELAY);
  for (uint8_t b = 0; b < bracos_ativos() && b < 2; ++b) {
    static Biblioteca copia;
    copia = bib[b];
    copia.total = 0;
    for (int i = 0; i < bib[b].total; ++i) {
      const Entrada *e = &bib[b].e[i];
      if (e->fabrica || usada(b, e->nome)) {
        copia.e[copia.total++] = *e;
      } else {
        ESP_LOGI(TAG, "Braco %u: pose \"%s\" sem uso, apagada.", b, e->nome);
      }
    }
    if (copia.total == bib[b].total) continue;
    memset(&copia.e[copia.total], 0, (POSES_MAX_POR_BRACO - copia.total) * sizeof(Entrada));
    const esp_err_t erro = gravar(b, &copia);
    if (erro == ESP_OK) {
      bib[b] = copia;
    } else {
      resultado = erro;
    }
  }
  xSemaphoreGive(trava);
  return resultado;
}
