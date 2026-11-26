#include "comando_json.h"
#include "posicoes/posicoes.h"
#include "sequencia/sequencia.h"

// Bits dos campos aceitos no objeto principal.
#define C_ACTION  (1u << 0)
#define C_BRACO   (1u << 1)
#define C_ANGULO  (1u << 2)
#define C_POSE    (1u << 3)
#define C_ANGULOS (1u << 4)
#define C_ATUAL   (1u << 5)
#define C_OP      (1u << 6)
#define C_INDICE  (1u << 7)
#define C_DE      (1u << 8)
#define C_PARA    (1u << 9)
#define C_ETAPA   (1u << 10)

// Bits dos campos aceitos em "etapa".
#define E_ACAO    (1u << 0)
#define E_BRACO   (1u << 1)
#define E_POSE    (1u << 2)
#define E_GARRA   (1u << 3)
#define E_TEMPO   (1u << 4)
#define E_ANGULOS (1u << 5)

typedef struct {
  const char *nome;
  unsigned bit;
} Campo;

static const Campo CAMPOS[] = {
  {"action", C_ACTION}, {"braco", C_BRACO}, {"angulo", C_ANGULO}, {"pose", C_POSE},
  {"angulos", C_ANGULOS}, {"atual", C_ATUAL}, {"op", C_OP}, {"indice", C_INDICE},
  {"de", C_DE}, {"para", C_PARA}, {"etapa", C_ETAPA},
};

static const Campo CAMPOS_ETAPA[] = {
  {"acao", E_ACAO}, {"braco", E_BRACO}, {"pose", E_POSE}, {"garra", E_GARRA},
  {"tempo", E_TEMPO}, {"angulos", E_ANGULOS},
};

static bool inteiro(const cJSON *item, int minimo, int maximo) {
  return cJSON_IsNumber(item) && isfinite(item->valuedouble) &&
        item->valuedouble >= minimo && item->valuedouble <= maximo &&
        floor(item->valuedouble) == item->valuedouble;
}

// Marca os campos presentes; false se houver campo desconhecido ou repetido.
static bool lerCampos(const cJSON *obj, const Campo *tabela, size_t n, unsigned *campos) {
  *campos = 0;
  for (const cJSON *campo = obj->child; campo; campo = campo->next) {
    unsigned bit = 0;
    for (size_t i = 0; i < n; ++i) {
      if (strcmp(campo->string, tabela[i].nome) == 0) bit = tabela[i].bit;
    }
    if (!bit || (*campos & bit)) return false;
    *campos |= bit;
  }
  return true;
}

// Campos fora de permitidos ou obrigatorios ausentes invalidam o comando.
static bool conferir(unsigned campos, unsigned permitidos, unsigned obrigatorios) {
  return (campos & ~permitidos) == 0 && (campos & obrigatorios) == obrigatorios;
}

static bool lerNome(const cJSON *item, NomePose out) {
  if (!cJSON_IsString(item) || !posicoes_nome_valido(item->valuestring)) return false;
  strlcpy(out, item->valuestring, sizeof(NomePose));
  return true;
}

// "angulos": exatamente 3 inteiros de 0 a 180 (base, ombro, cotovelo).
static bool lerAngulos(const cJSON *lista, int out[3]) {
  if (!cJSON_IsArray(lista) || cJSON_GetArraySize(lista) != 3) return false;
  for (int i = 0; i < 3; ++i) {
    const cJSON *item = cJSON_GetArrayItem(lista, i);
    if (!inteiro(item, 0, 180)) return false;
    out[i] = item->valueint;
  }
  return true;
}

static bool lerAcao(const char *acao, ComandoJson *c) {
  static const struct { const char *nome; ComandoAcao acao; } SIMPLES[] = {
    {"iniciar", JSON_INICIAR},
    {"ciclo", JSON_CICLO},
    {"cancelar", JSON_CANCELAR},
    {"parar", JSON_PARAR},
    {"abrir_garra", JSON_ABRIR_GARRA},
    {"fechar_garra", JSON_FECHAR_GARRA},
    {"repouso", JSON_REPOUSO},
    {"set_position", JSON_SET_POSITION},
    {"get_position", JSON_GET_POSITION},
    {"get_sequence", JSON_GET_SEQUENCE},
    {"set_sequence", JSON_SET_SEQUENCE},
    {"carrinho_p1", JSON_CARRINHO_P1},
    {"carrinho_p2", JSON_CARRINHO_P2},
    {"carrinho_parar", JSON_CARRINHO_PARAR},
    {"get_carrinho", JSON_GET_CARRINHO},
  };
  static const char *const EIXOS[] = {
    "mexer_base", "mexer_ombro", "mexer_cotovelo", "mexer_garra"
  };
  for (size_t i = 0; i < sizeof(SIMPLES) / sizeof(SIMPLES[0]); ++i) {
    if (strcmp(acao, SIMPLES[i].nome) == 0) {
      c->acao = SIMPLES[i].acao;
      return true;
    }
  }
  for (uint8_t i = 0; i < 4; ++i) {
    if (strcmp(acao, EIXOS[i]) == 0) {
      c->acao = JSON_EIXO;
      c->eixo = i;
      return true;
    }
  }
  return false;
}

// "etapa" de set_sequence/inserir. "angulos" so em "mover": cria pose nova.
static bool lerEtapa(const cJSON *obj, ComandoJson *c) {
  unsigned campos;
  if (!cJSON_IsObject(obj) || !lerCampos(obj, CAMPOS_ETAPA, sizeof(CAMPOS_ETAPA) / sizeof(CAMPOS_ETAPA[0]), &campos)) return false;
  const cJSON *acao = cJSON_GetObjectItemCaseSensitive(obj, "acao");
  Etapa *e = &c->etapa;
  if (!cJSON_IsString(acao) || !sequencia_acao_por_nome(acao->valuestring, &e->acao)) return false;

  unsigned permitidos = E_ACAO | E_TEMPO, obrigatorios = E_ACAO;
  switch (e->acao) {
    case MOVER:   permitidos |= E_BRACO | E_POSE | E_GARRA | E_ANGULOS; obrigatorios |= E_BRACO | E_POSE | E_GARRA; break;
    case GARRA:   permitidos |= E_BRACO | E_GARRA; obrigatorios |= E_BRACO | E_GARRA; break;
    case ESPERAR: obrigatorios |= E_TEMPO; break;
    default:      break;
  }
  if (!conferir(campos, permitidos, obrigatorios)) return false;

  const cJSON *braco = cJSON_GetObjectItemCaseSensitive(obj, "braco");
  const cJSON *pose = cJSON_GetObjectItemCaseSensitive(obj, "pose");
  const cJSON *garra = cJSON_GetObjectItemCaseSensitive(obj, "garra");
  const cJSON *tempo = cJSON_GetObjectItemCaseSensitive(obj, "tempo");
  const cJSON *angulos = cJSON_GetObjectItemCaseSensitive(obj, "angulos");
  if (braco && !inteiro(braco, 0, 1)) return false;
  if (pose && !lerNome(pose, e->pose)) return false;
  if (garra && !lerNome(garra, e->garra)) return false;
  if (tempo && !inteiro(tempo, 0, SEQUENCIA_TEMPO_MAX_MS)) return false;
  if (angulos && !lerAngulos(angulos, c->angulos)) return false;
  e->braco = braco ? (uint8_t)braco->valueint : 0;
  e->tempo = tempo ? (uint32_t)tempo->valueint : sequencia_tempo_padrao(e->acao);
  c->temAngulos = angulos != NULL;
  return true;
}

bool comandoJsonParse(const char *dados, size_t tamanho, ComandoJson *saida) {
  if (!dados || !saida || tamanho == 0 || tamanho > COMANDO_JSON_MAX || memchr(dados, '\0', tamanho)) return false;
  char texto[COMANDO_JSON_MAX + 1];
  memcpy(texto, dados, tamanho);
  texto[tamanho] = '\0';
  cJSON *json = cJSON_ParseWithOpts(texto, NULL, true);
  if (!json) return false;
  bool valido = false;
  ComandoJson comando = {0};
  unsigned campos;
  const cJSON *action = cJSON_GetObjectItemCaseSensitive(json, "action");
  const cJSON *braco = cJSON_GetObjectItemCaseSensitive(json, "braco");
  const cJSON *angulo = cJSON_GetObjectItemCaseSensitive(json, "angulo");
  const cJSON *pose = cJSON_GetObjectItemCaseSensitive(json, "pose");
  const cJSON *angulos = cJSON_GetObjectItemCaseSensitive(json, "angulos");
  const cJSON *atual = cJSON_GetObjectItemCaseSensitive(json, "atual");
  const cJSON *op = cJSON_GetObjectItemCaseSensitive(json, "op");
  const cJSON *indice = cJSON_GetObjectItemCaseSensitive(json, "indice");
  const cJSON *de = cJSON_GetObjectItemCaseSensitive(json, "de");
  const cJSON *para = cJSON_GetObjectItemCaseSensitive(json, "para");
  const cJSON *etapa = cJSON_GetObjectItemCaseSensitive(json, "etapa");

  // Rejeitar campos desconhecidos e duplicados para evitar comandos ambiguos.
  if (!cJSON_IsObject(json) || !cJSON_IsString(action) ||
      !lerCampos(json, CAMPOS, sizeof(CAMPOS) / sizeof(CAMPOS[0]), &campos) ||
      !lerAcao(action->valuestring, &comando)) goto fim;

  // Tipos dos campos presentes.
  if (braco && !inteiro(braco, 0, 1)) goto fim;
  if (angulo && !inteiro(angulo, 0, 180)) goto fim;
  if (pose && !lerNome(pose, comando.pose)) goto fim;
  if (angulos && !lerAngulos(angulos, comando.angulos)) goto fim;
  if (atual && !cJSON_IsTrue(atual)) goto fim;
  if (indice && !inteiro(indice, 0, SEQUENCIA_MAX_ETAPAS)) goto fim;
  if (de && !inteiro(de, 0, SEQUENCIA_MAX_ETAPAS - 1)) goto fim;
  if (para && !inteiro(para, 0, SEQUENCIA_MAX_ETAPAS - 1)) goto fim;
  comando.braco = braco ? (uint8_t)braco->valueint : 0;
  comando.angulo = angulo ? angulo->valueint : 0;
  comando.temAngulo = angulo != NULL;
  comando.temAngulos = angulos != NULL;
  comando.atual = atual != NULL;
  comando.indice = indice ? (uint16_t)indice->valueint : 0;
  comando.de = de ? (uint16_t)de->valueint : 0;
  comando.para = para ? (uint16_t)para->valueint : 0;

  // Campos permitidos e obrigatorios de cada acao.
  unsigned permitidos = C_ACTION, obrigatorios = C_ACTION;
  switch (comando.acao) {
    case JSON_INICIAR:
    case JSON_CICLO:
    case JSON_CANCELAR:
    case JSON_PARAR:
    case JSON_GET_SEQUENCE:
    case JSON_CARRINHO_P1:
    case JSON_CARRINHO_P2:
    case JSON_CARRINHO_PARAR:
    case JSON_GET_CARRINHO:
      break;
    case JSON_EIXO:
      permitidos |= C_BRACO | C_ANGULO;
      obrigatorios |= C_ANGULO;
      break;
    case JSON_ABRIR_GARRA:
    case JSON_FECHAR_GARRA:
    case JSON_REPOUSO:
      permitidos |= C_BRACO;
      break;
    case JSON_GET_POSITION:
      permitidos |= C_BRACO;
      obrigatorios |= C_BRACO;
      break;
    case JSON_SET_POSITION: {
      // Exatamente uma origem para os angulos.
      const int origens = (angulo != NULL) + (angulos != NULL) + (atual != NULL);
      if (origens != 1) goto fim;
      permitidos |= C_BRACO | C_POSE | C_ANGULO | C_ANGULOS | C_ATUAL;
      obrigatorios |= C_BRACO | C_POSE;
      break;
    }
    case JSON_SET_SEQUENCE: {
      static const struct { const char *nome; OperacaoSequencia op; unsigned campos; } OPS[] = {
        {"inserir", OP_INSERIR, C_INDICE | C_ETAPA},
        {"remover", OP_REMOVER, C_INDICE},
        {"mover", OP_MOVER, C_DE | C_PARA},
        {"restaurar", OP_RESTAURAR, 0},
      };
      if (!cJSON_IsString(op)) goto fim;
      bool encontrada = false;
      for (size_t i = 0; i < sizeof(OPS) / sizeof(OPS[0]); ++i) {
        if (strcmp(op->valuestring, OPS[i].nome) == 0) {
          comando.op = OPS[i].op;
          permitidos |= C_OP | OPS[i].campos;
          obrigatorios |= C_OP | OPS[i].campos;
          encontrada = true;
        }
      }
      if (!encontrada) goto fim;
      if (comando.op == OP_INSERIR && !lerEtapa(etapa, &comando)) goto fim;
      break;
    }
  }
  if (!conferir(campos, permitidos, obrigatorios)) goto fim;

  *saida = comando;
  valido = true;
fim:
  cJSON_Delete(json);
  return valido;
}
