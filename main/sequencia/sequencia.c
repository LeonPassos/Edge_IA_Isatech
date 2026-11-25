#include "sequencia/sequencia.h"
#include "bracos/bracos.h"
#include "posicoes/posicoes.h"
#include <nvs.h>
#include <freertos/semphr.h>

static const char *TAG = "sequencia";

#define NAMESPACE "sequencia"
#define CHAVE     "ciclo"
#define VERSAO    1
#define TAMANHO(v) (sizeof(v) / sizeof((v)[0]))

#define VAI(b, pose, garra)  {MOVER, b, pose, POSE_GARRA_##garra, MOVIMENTO_MS}
#define PINCA(b, garra, t)   {GARRA, b, "", POSE_GARRA_##garra, t}
#define SEM_BRACO(acao, t)   {acao, 0, "", "", t}

// Ciclo de fabrica. MOVER e GARRA: o tempo e a acomodacao contada depois do
// fim do movimento. Esteira e espera: o tempo conta a partir do inicio.
static const Etapa CICLO_FABRICA[] = {
  VAI(0, POSE_REPOUSO, ABERTA),
  VAI(1, POSE_REPOUSO, ABERTA),
  VAI(0, "acima_cubo", ABERTA),
  VAI(0, "descer_para_cubo", ABERTA),
  VAI(0, "pega_cubo", ABERTA),
  PINCA(0, FECHADA, GARRA_MS),
  VAI(0, "acima_cubo", FECHADA),
  VAI(0, "acima_esteira", FECHADA),
  VAI(0, "entrega_esteira", FECHADA),
  PINCA(0, ABERTA, GARRA_MS),
  VAI(0, "acima_esteira", ABERTA),
  VAI(0, POSE_REPOUSO, FECHADA),
  SEM_BRACO(LIGAR_ESTEIRA, ESTEIRA_MS),
  SEM_BRACO(DESLIGAR_ESTEIRA, ACOMODAR_MS),
  VAI(1, "para_esteira", ABERTA),
  VAI(1, "pega_cubo_esteira", ABERTA),
  PINCA(1, FECHADA, MOVIMENTO_MS),
  VAI(1, "acima_esteira", FECHADA),
  VAI(1, "acima_esteira", FECHADA),
  VAI(1, "entrega_saida", FECHADA),
  PINCA(1, ABERTA, GARRA_MS),
  VAI(1, "para_esteira", ABERTA),
  VAI(1, POSE_REPOUSO, FECHADA),
};
static_assert(TAMANHO(CICLO_FABRICA) <= SEQUENCIA_MAX_ETAPAS, "Ciclo de fabrica grande demais");

static const Etapa RETORNO[] = {
  VAI(0, POSE_REPOUSO, ABERTA),
  VAI(1, POSE_REPOUSO, ABERTA),
};

static const char *const NOMES_ACAO[ACAO_TOTAL] = {
  [MOVER] = "mover",
  [GARRA] = "garra",
  [LIGAR_ESTEIRA] = "ligar_esteira",
  [DESLIGAR_ESTEIRA] = "desligar_esteira",
  [ESPERAR] = "esperar",
};

// Gravado inteiro na NVS.
typedef struct {
  uint16_t versao;
  uint16_t tamanhoEtapa;
  uint16_t total;
  Etapa etapas[SEQUENCIA_MAX_ETAPAS];
} Armazenada;

static Armazenada ciclo;     // em uso
static Armazenada rascunho;  // edicao: validada antes de substituir o ciclo
static Sequencia visaoCiclo = {ciclo.etapas, 0};
static const Sequencia visaoRetorno = {RETORNO, TAMANHO(RETORNO)};
static SemaphoreHandle_t trava = NULL;
static const char *ultimoErro = "";

const char *sequencia_nome_acao(uint8_t acao) {
  return acao < ACAO_TOTAL ? NOMES_ACAO[acao] : "?";
}

bool sequencia_acao_por_nome(const char *nome, uint8_t *acao) {
  for (uint8_t a = 0; a < ACAO_TOTAL; ++a) {
    if (strcmp(nome, NOMES_ACAO[a]) == 0) {
      *acao = a;
      return true;
    }
  }
  return false;
}

uint32_t sequencia_tempo_padrao(uint8_t acao) {
  switch (acao) {
    case MOVER:            return MOVIMENTO_MS;
    case GARRA:            return GARRA_MS;
    case LIGAR_ESTEIRA:    return ESTEIRA_MS;
    case DESLIGAR_ESTEIRA: return ACOMODAR_MS;
    default:               return 0;
  }
}

const char *sequencia_erro(void) {
  return ultimoErro;
}

const Sequencia *sequencia_ciclo(void) {
  return &visaoCiclo;
}

const Sequencia *sequencia_retorno(void) {
  return &visaoRetorno;
}

// Valida e normaliza (campos sem uso zerados). Define ultimoErro.
static bool validarEtapa(Etapa *e) {
  e->pose[NOME_POSE_MAX] = '\0';
  e->garra[NOME_POSE_MAX] = '\0';
  if (e->acao >= ACAO_TOTAL) {
    ultimoErro = "acao desconhecida";
    return false;
  }
  if (e->tempo > SEQUENCIA_TEMPO_MAX_MS) {
    ultimoErro = "tempo acima de 60000 ms";
    return false;
  }
  if (e->acao != MOVER && e->acao != GARRA) {
    e->braco = 0;
    memset(e->pose, 0, sizeof(e->pose));
    memset(e->garra, 0, sizeof(e->garra));
    return true;
  }
  if (e->braco >= bracos_ativos()) {
    ultimoErro = "braco nao esta ativo";
    return false;
  }
  if (!posicoes_eh_garra(e->braco, e->garra)) {
    ultimoErro = "garra deve ser uma pose de garra existente no braco";
    return false;
  }
  if (e->acao == GARRA) {
    memset(e->pose, 0, sizeof(e->pose));
    return true;
  }
  if (!posicoes_existe(e->braco, e->pose) || posicoes_eh_garra(e->braco, e->pose)) {
    ultimoErro = "pose deve ser uma pose de local existente no braco";
    return false;
  }
  return true;
}

static esp_err_t gravar(const Armazenada *a) {
  nvs_handle_t h;
  esp_err_t erro = nvs_open(NAMESPACE, NVS_READWRITE, &h);
  if (erro != ESP_OK) return erro;
  erro = nvs_set_blob(h, CHAVE, a, sizeof(*a));
  if (erro == ESP_OK) erro = nvs_commit(h);
  nvs_close(h);
  return erro;
}

static void carregarFabrica(Armazenada *a) {
  memset(a, 0, sizeof(*a));
  a->versao = VERSAO;
  a->tamanhoEtapa = sizeof(Etapa);
  a->total = TAMANHO(CICLO_FABRICA);
  memcpy(a->etapas, CICLO_FABRICA, sizeof(CICLO_FABRICA));
}

// Troca o ciclo em uso pelo rascunho ja validado e gravado.
static void publicarRascunho(void) {
  xSemaphoreTake(trava, portMAX_DELAY);
  ciclo = rascunho;
  visaoCiclo.total = ciclo.total;
  xSemaphoreGive(trava);
  posicoes_remover_nao_usadas(sequencia_usa_pose);
}

bool sequencia_usa_pose(uint8_t braco, const char *pose) {
  // Lido sem trava: o ciclo so muda na tarefa da celula, que e quem chama.
  for (size_t i = 0; i < ciclo.total; ++i) {
    const Etapa *e = &ciclo.etapas[i];
    if ((e->acao == MOVER || e->acao == GARRA) && e->braco == braco &&
        (strcmp(e->pose, pose) == 0 || strcmp(e->garra, pose) == 0)) return true;
  }
  return false;
}

esp_err_t get_sequence(Etapa *etapas, size_t max, size_t *total) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (total == NULL || (etapas == NULL && max > 0)) return ESP_ERR_INVALID_ARG;
  xSemaphoreTake(trava, portMAX_DELAY);
  *total = ciclo.total;
  const size_t n = ciclo.total < max ? ciclo.total : max;
  if (n > 0) memcpy(etapas, ciclo.etapas, n * sizeof(Etapa));
  xSemaphoreGive(trava);
  return ESP_OK;
}

// Valida o rascunho inteiro, grava e passa a usa-lo.
static esp_err_t aplicarRascunho(void) {
  if (rascunho.total == 0) {
    ultimoErro = "a sequencia precisa de pelo menos uma etapa";
    return ESP_ERR_INVALID_ARG;
  }
  for (size_t i = 0; i < rascunho.total; ++i) {
    if (!validarEtapa(&rascunho.etapas[i])) return ESP_ERR_INVALID_ARG;
  }
  memset(&rascunho.etapas[rascunho.total], 0, (SEQUENCIA_MAX_ETAPAS - rascunho.total) * sizeof(Etapa));
  const esp_err_t erro = gravar(&rascunho);
  if (erro != ESP_OK) {
    ultimoErro = "falha ao gravar na NVS";
    ESP_LOGE(TAG, "Falha ao gravar o ciclo: %s", esp_err_to_name(erro));
    return erro;
  }
  publicarRascunho();
  ESP_LOGI(TAG, "Ciclo gravado: %u etapas.", rascunho.total);
  return ESP_OK;
}

esp_err_t set_sequence(const Etapa *etapas, size_t total) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (etapas == NULL || total > SEQUENCIA_MAX_ETAPAS) {
    ultimoErro = "mais de 48 etapas";
    return ESP_ERR_INVALID_ARG;
  }
  rascunho = ciclo;
  rascunho.total = total;
  memcpy(rascunho.etapas, etapas, total * sizeof(Etapa));
  return aplicarRascunho();
}

esp_err_t sequencia_inserir(size_t indice, const Etapa *etapa) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (etapa == NULL || indice > ciclo.total) {
    ultimoErro = "indice fora da sequencia";
    return ESP_ERR_INVALID_ARG;
  }
  if (ciclo.total >= SEQUENCIA_MAX_ETAPAS) {
    ultimoErro = "sequencia cheia (48 etapas)";
    return ESP_ERR_INVALID_ARG;
  }
  rascunho = ciclo;
  memmove(&rascunho.etapas[indice + 1], &rascunho.etapas[indice], (rascunho.total - indice) * sizeof(Etapa));
  rascunho.etapas[indice] = *etapa;
  ++rascunho.total;
  return aplicarRascunho();
}

esp_err_t sequencia_remover(size_t indice) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (indice >= ciclo.total) {
    ultimoErro = "indice fora da sequencia";
    return ESP_ERR_INVALID_ARG;
  }
  rascunho = ciclo;
  memmove(&rascunho.etapas[indice], &rascunho.etapas[indice + 1], (rascunho.total - indice - 1) * sizeof(Etapa));
  --rascunho.total;
  return aplicarRascunho();
}

esp_err_t sequencia_mover(size_t de, size_t para) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  if (de >= ciclo.total || para >= ciclo.total) {
    ultimoErro = "indice fora da sequencia";
    return ESP_ERR_INVALID_ARG;
  }
  rascunho = ciclo;
  const Etapa e = rascunho.etapas[de];
  if (de < para) {
    memmove(&rascunho.etapas[de], &rascunho.etapas[de + 1], (para - de) * sizeof(Etapa));
  } else {
    memmove(&rascunho.etapas[para + 1], &rascunho.etapas[para], (de - para) * sizeof(Etapa));
  }
  rascunho.etapas[para] = e;
  return aplicarRascunho();
}

esp_err_t sequencia_restaurar(void) {
  if (trava == NULL) return ESP_ERR_INVALID_STATE;
  carregarFabrica(&rascunho);
  return aplicarRascunho();
}

esp_err_t sequencia_init(void) {
  if (trava != NULL) return ESP_ERR_INVALID_STATE;
  trava = xSemaphoreCreateMutex();
  if (trava == NULL) return ESP_ERR_NO_MEM;

  nvs_handle_t h;
  size_t tamanho = sizeof(rascunho);
  bool lida = false;
  if (nvs_open(NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
    lida = nvs_get_blob(h, CHAVE, &rascunho, &tamanho) == ESP_OK && tamanho == sizeof(rascunho) &&
           rascunho.versao == VERSAO && rascunho.tamanhoEtapa == sizeof(Etapa) &&
           rascunho.total > 0 && rascunho.total <= SEQUENCIA_MAX_ETAPAS;
    nvs_close(h);
  }
  for (size_t i = 0; lida && i < rascunho.total; ++i) {
    if (!validarEtapa(&rascunho.etapas[i])) {
      ESP_LOGW(TAG, "Ciclo gravado invalido na etapa %u (%s); usando o de fabrica.", i, ultimoErro);
      lida = false;
    }
  }
  if (!lida) carregarFabrica(&rascunho);
  ciclo = rascunho;
  visaoCiclo.total = ciclo.total;
  ESP_LOGI(TAG, "Ciclo %s: %u etapas.", lida ? "carregado da NVS" : "de fabrica", ciclo.total);
  return ESP_OK;
}
