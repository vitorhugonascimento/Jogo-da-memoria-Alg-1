/*
 * JOGO DA MEMÓRIA — INTERFACE GRÁFICA (Allegro 5)  [bônus do trabalho]
 * Algoritmos II — UTFPR Dois Vizinhos
 *
 * Tema: amigos do grupo. As cartas mostram 11 fotos da pasta "imagens":
 *   imagens/foto01.png ... imagens/foto11.png
 * Se alguma foto faltar, a carta usa uma forma colorida no lugar (o jogo não quebra).
 *
 * Compilar (Linux):
 *   gcc jogo_memoria_allegro.c -o jogo_memoria_allegro \
 *       $(pkg-config --cflags --libs allegro-5 allegro_primitives-5 allegro_font-5 allegro_image-5) -lm
 * Compilar (Windows, MSYS2 UCRT64) — tudo em uma única linha:
 *   gcc jogo_memoria_allegro.c -o jogo.exe -lallegro -lallegro_main -lallegro_font
 *       -lallegro_primitives -lallegro_image -lm
 *
 * IMPORTANTE: rode o programa a partir da pasta que contém "imagens/" — os caminhos
 * das fotos e o arquivo jogo_salvo.bin são relativos à pasta onde o programa é executado.
 *
 * Como jogar: clique em duas cartas por turno.
 *   Par igual     -> +10 pontos e as cartas somem.
 *   Par diferente -> -2 pontos e as cartas desviram.
 * Durante o jogo só existe o botão Menu (canto superior direito): Salvar / Sair / Cancelar.
 * "Sair" volta ao menu inicial e só pergunta "Deseja sair sem salvar?" se houve jogada nova
 * desde o último salvamento. ESC abre/fecha o Menu.
 * O arquivo jogo_salvo.bin tem o mesmo formato da versão de terminal.
 *
 * Mapa do código:
 *   1. Constantes e tipos
 *   2. Matriz dinâmica (malloc/calloc/free)      5. Fotos e desenho (cartas, botões, telas)
 *   3. Regras do jogo                            6. Turno, ações e entrada
 *   4. Arquivo binário (fwrite/fread)            7. main (laço de eventos do Allegro)
 */
 
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
 
#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <allegro5/allegro_font.h>
#include <allegro5/allegro_image.h>
 
/* ======================= 1. CONSTANTES E TIPOS ======================= */
 
#define LARGURA 1000
#define ALTURA   700
#define FPS     60.0
#define PI      3.14159265f
 
#define ARQUIVO_SAVE "jogo_salvo.bin"
#define PTS_ACERTO   10
#define PTS_ERRO      2
#define TEMPO_ACERTO 0.8      /* segundos mostrando um par certo   */
#define TEMPO_ERRO   1.2      /* segundos mostrando um par errado  */
#define MAX_FOTOS    11       /* valores das cartas vão de 1 a 11  */
 
enum { OCULTA, VIRADA, ENCONTRADA };     /* estados da carta */
 
/* Paleta roxa do tema */
#define COR_FUNDO    al_map_rgb(37, 16, 68)
#define COR_TEXTO    al_map_rgb(255, 250, 255)
#define COR_SUAVE    al_map_rgb(232, 200, 255)
#define COR_OK       al_map_rgb(104, 245, 160)
#define COR_ERRO     al_map_rgb(255, 113, 130)
#define COR_DESTAQUE al_map_rgb(255, 219, 87)    /* amarelo dos títulos        */
#define COR_BORDA    al_map_rgb(89, 245, 228)    /* turquesa da moldura        */
#define COR_ROSA     al_map_rgb(255, 133, 207)   /* borda de botões e painel   */
 
/* Caixa "Salvar o jogo?" */
#define PAINEL_X 150
#define PAINEL_Y 230
#define PAINEL_W 700
#define PAINEL_H 270
 
typedef struct {
    int valor;    /* identifica o par (1, 2, 3...): cartas iguais têm o mesmo valor */
    int estado;   /* OCULTA, VIRADA ou ENCONTRADA                                   */
} Carta;
 
/* Dados gerais da partida: é a primeira coisa gravada no arquivo binário */
typedef struct {
    int total, linhas, colunas;   /* quantidade de cartas e formato da matriz */
    int pontos, pares;            /* pontuação atual e pares já encontrados   */
} Cabecalho;
 
/* Partida completa. Só 'info' e 'matriz' vão para o arquivo; o resto é do turno/visual. */
typedef struct {
    Cabecalho info;
    Carta **matriz;        /* matriz dinâmica de cartas                       */
    float *anim;           /* vetor dinâmico: 0 = carta de costas, 1 = de frente */
    int primeira, segunda; /* índices das cartas viradas no turno (-1 = nenhuma) */
    double tempoResolver;  /* instante em que o par virado será resolvido     */
} Jogo;
 
typedef enum { TELA_MENU, TELA_QUANTIDADE, TELA_JOGO, TELA_FIM } Tela;
 
/* Painel aberto por cima da partida */
typedef enum { PAINEL_NENHUM, PAINEL_MENU, PAINEL_SAIR } Painel;   /* SAIR = "Deseja sair sem salvar?" */
 
/* Ações dos botões (os valores 18, 20 e 22 são usados como ação das quantidades) */
enum { ACAO_NOVO = 100, ACAO_CARREGAR, ACAO_SAIR, ACAO_VOLTAR, ACAO_MENU,
       ACAO_PAINEL_SALVAR, ACAO_PAINEL_SAIR, ACAO_CANCELAR,     /* painel do Menu          */
       ACAO_SAIR_SALVAR, ACAO_SAIR_NAO,                         /* "Deseja sair sem salvar?" */
       ACAO_JOGAR_DE_NOVO, ACAO_IR_MENU };
 
typedef struct {
    int acao;
    float x, y, w, h;
    const char *texto;
} Botao;
 
typedef struct {
    float x0, y0;   /* canto superior esquerdo do tabuleiro */
    float w, h;     /* tamanho de cada carta                */
    float gap;      /* espaço entre cartas                  */
} Layout;
 
/* Estado geral do programa */
typedef struct {
    Tela tela;
    Jogo jogo;
    int rodando;
    int temSave;          /* existe jogo salvo? (evita abrir o arquivo a cada quadro) */
    int ultimoTotal;      /* cartas da última partida (para "Jogar novamente")        */
    Painel painel;        /* painel aberto por cima da partida (ou PAINEL_NENHUM)     */
    int alterado;         /* 1 = houve jogada desde o último salvamento               */
    int sairDoPrograma;   /* ao confirmar a saída: 1 = fecha o programa, 0 = menu     */
    float mx, my;         /* posição do mouse                                         */
    char msg[64];         /* mensagem temporária na tela                              */
    ALLEGRO_COLOR msgCor;
    double msgAte;
} App;
 
static ALLEGRO_FONT *g_fonte = NULL;                 /* fonte embutida do Allegro            */
static ALLEGRO_BITMAP *g_fotos[MAX_FOTOS] = { NULL }; /* foto do valor v fica em g_fotos[v-1] */
 
#define MAX_BOTOES 8
 
/* ======================= 2. MATRIZ DINÂMICA ======================= */
 
/* Libera as 'linhas' primeiras linhas e depois o vetor de ponteiros */
static void liberarMatriz(Carta **m, int linhas) {
    if (m == NULL)
        return;
    for (int i = 0; i < linhas; i++)
        free(m[i]);
    free(m);
}
 
/* Aloca linhas x colunas (calloc zera: valor 0, estado OCULTA).
 * Se algo falhar, libera o que já reservou e devolve NULL. */
static Carta **alocarMatriz(int linhas, int colunas) {
    Carta **m = (Carta **) malloc(linhas * sizeof(Carta *));
    if (m == NULL)
        return NULL;
 
    for (int i = 0; i < linhas; i++) {
        m[i] = (Carta *) calloc(colunas, sizeof(Carta));
        if (m[i] == NULL) {
            liberarMatriz(m, i);
            return NULL;
        }
    }
    return m;
}
 
static void liberarJogo(Jogo *jogo) {
    liberarMatriz(jogo->matriz, jogo->info.linhas);
    free(jogo->anim);
    jogo->matriz = NULL;
    jogo->anim = NULL;
}
 
/* Prepara a memória de uma partida com o formato descrito em 'cab'.
 * Usada tanto por "novo jogo" quanto por "carregar". 1 = ok, 0 = sem memória. */
static int alocarJogo(Jogo *jogo, const Cabecalho *cab) {
    jogo->info = *cab;
    jogo->matriz = alocarMatriz(cab->linhas, cab->colunas);
    jogo->anim = (float *) calloc(cab->total, sizeof(float));
    jogo->primeira = jogo->segunda = -1;
    jogo->tempoResolver = 0;
 
    if (jogo->matriz != NULL && jogo->anim != NULL)
        return 1;
    liberarJogo(jogo);
    return 0;
}
 
/* ======================= 3. REGRAS DO JOGO ======================= */
 
/* Formato da matriz para cada quantidade permitida. 0 = quantidade inválida */
static int dimensoes(int total, int *linhas, int *colunas) {
    switch (total) {
        case 18: *linhas = 3; *colunas = 6;  return 1;
        case 20: *linhas = 4; *colunas = 5;  return 1;
        case 22: *linhas = 2; *colunas = 11; return 1;
    }
    return 0;
}
 
/* Acessa uma carta pelo índice linear (0 .. total-1) */
static Carta *cartaIdx(const Jogo *jogo, int idx) {
    return &jogo->matriz[idx / jogo->info.colunas][idx % jogo->info.colunas];
}
 
/* Novo jogo: aloca, distribui os pares (1,1,2,2,...) e embaralha. 1 = ok */
static int criarNovoJogo(Jogo *jogo, int total) {
    int linhas, colunas;
    if (!dimensoes(total, &linhas, &colunas))
        return 0;
 
    Cabecalho cab = { total, linhas, colunas, 0, 0 };
    if (!alocarJogo(jogo, &cab))
        return 0;
 
    for (int i = 0; i < total; i++)
        cartaIdx(jogo, i)->valor = i / 2 + 1;
 
    for (int i = total - 1; i > 0; i--) {          /* Fisher-Yates */
        int k = rand() % (i + 1);
        int tmp = cartaIdx(jogo, i)->valor;
        cartaIdx(jogo, i)->valor = cartaIdx(jogo, k)->valor;
        cartaIdx(jogo, k)->valor = tmp;
    }
    return 1;
}
 
/* ======================= 4. ARQUIVO BINÁRIO ======================= */
 
static int existeSave(void) {
    FILE *f = fopen(ARQUIVO_SAVE, "rb");
    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}
 
/* Formato: [Cabecalho] + cartas (linha por linha).
 * Uma carta virada no meio do turno é gravada como OCULTA (senão ficaria "presa" ao carregar). */
static int salvarJogo(const Jogo *jogo) {
    FILE *f = fopen(ARQUIVO_SAVE, "wb");
    if (f == NULL)
        return 0;
 
    int ok = (fwrite(&jogo->info, sizeof(Cabecalho), 1, f) == 1);
    for (int i = 0; ok && i < jogo->info.linhas; i++) {
        for (int j = 0; ok && j < jogo->info.colunas; j++) {
            Carta c = jogo->matriz[i][j];
            if (c.estado == VIRADA)
                c.estado = OCULTA;
            ok = (fwrite(&c, sizeof(Carta), 1, f) == 1);
        }
    }
    if (fclose(f) != 0)      /* fclose descarrega o buffer: se falhar, o save não é confiável */
        ok = 0;
    return ok;
}
 
/* Confere se as cartas lidas do arquivo fazem sentido: valores e estados válidos, cada valor
 * exatamente 2 vezes, nenhum par "meio encontrado" e contagem de pares coerente com o cabeçalho.
 * Também desvira qualquer carta que tenha sido gravada como VIRADA. 1 = válido */
static int validarCartas(Carta **m, const Cabecalho *cab) {
    int qtd[MAX_FOTOS + 1] = { 0 }, achadas[MAX_FOTOS + 1] = { 0 }, encontradas = 0;
 
    for (int i = 0; i < cab->linhas; i++) {
        for (int j = 0; j < cab->colunas; j++) {
            Carta *c = &m[i][j];
            if (c->valor < 1 || c->valor > cab->total / 2 || c->estado < OCULTA || c->estado > ENCONTRADA)
                return 0;
            qtd[c->valor]++;
            if (c->estado == VIRADA)
                c->estado = OCULTA;
            if (c->estado == ENCONTRADA) {
                achadas[c->valor]++;
                encontradas++;
            }
        }
    }
    for (int v = 1; v <= cab->total / 2; v++)
        if (qtd[v] != 2 || achadas[v] == 1)
            return 0;
    return encontradas == 2 * cab->pares;
}
 
/* Lê o arquivo na mesma ordem em que foi gravado e valida os dados. 1 = ok */
static int carregarJogo(Jogo *jogo) {
    FILE *f = fopen(ARQUIVO_SAVE, "rb");
    if (f == NULL)
        return 0;
 
    Cabecalho cab;
    int l, c;
    if (fread(&cab, sizeof(Cabecalho), 1, f) != 1 || !dimensoes(cab.total, &l, &c) ||
        l != cab.linhas || c != cab.colunas || cab.pares < 0 || cab.pares >= cab.total / 2) {
        fclose(f);
        return 0;
    }
    if (!alocarJogo(jogo, &cab)) {
        fclose(f);
        return 0;
    }
 
    int ok = 1;
    for (int i = 0; ok && i < l; i++)
        ok = (fread(jogo->matriz[i], sizeof(Carta), c, f) == (size_t) c);
    fclose(f);
 
    if (!ok || !validarCartas(jogo->matriz, &cab)) {
        liberarJogo(jogo);
        return 0;
    }
    return 1;
}
 
/* ======================= 5. FOTOS E DESENHO ======================= */
 
/* Carrega as 11 fotos uma única vez (depois de criar a janela). Foto ausente = NULL. */
static void carregarFotos(void) {
    char caminho[64];
    for (int i = 0; i < MAX_FOTOS; i++) {
        snprintf(caminho, sizeof(caminho), "imagens/foto%02d.png", i + 1);
        g_fotos[i] = al_load_bitmap(caminho);
        if (g_fotos[i] == NULL)
            fprintf(stderr, "Aviso: não foi possível carregar %s. Usando forma geométrica.\n", caminho);
    }
}
 
static void liberarFotos(void) {
    for (int i = 0; i < MAX_FOTOS; i++) {
        al_destroy_bitmap(g_fotos[i]);      /* aceita NULL: não faz nada */
        g_fotos[i] = NULL;
    }
}
 
static void usarIdentidade(void) {
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_use_transform(&t);
}
 
/* Texto ampliado (a fonte embutida tem só 8 px, então usamos uma transformação de escala).
 * 'alinhamento': ALLEGRO_ALIGN_LEFT / CENTRE / RIGHT em relação ao ponto (x, y). */
static void texto(const char *s, float x, float y, float escala, ALLEGRO_COLOR cor, int alinhamento) {
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_scale_transform(&t, escala, escala);
    al_translate_transform(&t, x, y);
    al_use_transform(&t);
    al_draw_text(g_fonte, cor, 0, 0, alinhamento, s);
    usarIdentidade();
}
 
static int dentro(float px, float py, float x, float y, float w, float h) {
    return px >= x && px <= x + w && py >= y && py <= y + h;
}
 
/* Polígono regular preenchido: "leque" de triângulos a partir do centro */
static void poligono(float cx, float cy, float raio, int lados, float rot, ALLEGRO_COLOR cor) {
    for (int i = 0; i < lados; i++) {
        float a1 = rot + 2 * PI * i / lados, a2 = rot + 2 * PI * (i + 1) / lados;
        al_draw_filled_triangle(cx, cy, cx + raio * cosf(a1), cy + raio * sinf(a1),
                                        cx + raio * cosf(a2), cy + raio * sinf(a2), cor);
    }
}
 
/* Plano B quando falta uma foto: cada valor (1..11) tem uma cor própria... */
static ALLEGRO_COLOR corDoValor(int valor) {
    static const unsigned char paleta[11][3] = {
        {231, 76, 60}, {52, 152, 219}, {39, 174, 96}, {241, 196, 15}, {155, 89, 182}, {230, 126, 34},
        {26, 188, 156}, {233, 30, 99}, {121, 85, 72}, {96, 125, 139}, {139, 195, 74}
    };
    const unsigned char *p = paleta[(valor - 1) % 11];
    return al_map_rgb(p[0], p[1], p[2]);
}
 
/* ...e uma forma própria, desenhada em volta de (0, 0) */
static void desenharForma(int valor, float r) {
    ALLEGRO_COLOR cor = corDoValor(valor);
    switch ((valor - 1) % 11) {
        case 0:  al_draw_filled_circle(0, 0, r, cor); break;
        case 1:  al_draw_filled_rectangle(-r * 0.85f, -r * 0.85f, r * 0.85f, r * 0.85f, cor); break;
        case 2:  poligono(0, r * 0.1f, r * 1.15f, 3, -PI / 2, cor); break;      /* triângulo */
        case 3:  poligono(0, 0, r * 1.2f, 4, -PI / 2, cor); break;              /* losango   */
        case 4:  al_draw_circle(0, 0, r * 0.78f, cor, r * 0.38f); break;        /* anel      */
        case 5:  al_draw_filled_rectangle(-r * 0.3f, -r, r * 0.3f, r, cor);     /* cruz      */
                 al_draw_filled_rectangle(-r, -r * 0.3f, r, r * 0.3f, cor); break;
        case 6:  poligono(0, 0, r, 6, 0, cor); break;                           /* hexágono  */
        case 7:  for (int i = 0; i < 10; i++) {                                 /* estrela   */
                     float a1 = -PI / 2 + i * PI / 5, a2 = a1 + PI / 5;
                     float r1 = (i % 2 ? 0.5f : 1.15f) * r, r2 = (i % 2 ? 1.15f : 0.5f) * r;
                     al_draw_filled_triangle(0, 0, r1 * cosf(a1), r1 * sinf(a1),
                                                   r2 * cosf(a2), r2 * sinf(a2), cor);
                 }
                 break;
        case 8:  poligono(0, 0, r * 1.1f, 5, -PI / 2, cor); break;              /* pentágono */
        case 9:  al_draw_line(-r, -r, r, r, cor, r * 0.4f);                     /* X         */
                 al_draw_line(-r, r, r, -r, cor, r * 0.4f); break;
        default: al_draw_filled_pieslice(0, 0, r, 0.6f, 2 * PI - 1.2f, cor); break;
    }
}
 
/* Carta centrada em (cx, cy). 'anim' vai de 0 (costas) a 1 (frente); o giro é feito
 * escalando a largura com |cos(PI * anim)|. */
static void desenharCarta(float cx, float cy, float w, float h, int valor, float anim, int hover) {
    float sx = fabsf(cosf(PI * anim));
    if (sx < 0.03f)
        sx = 0.03f;
 
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_scale_transform(&t, sx, 1.0f);
    al_translate_transform(&t, cx, cy);
    al_use_transform(&t);
 
    float hw = w / 2, hh = h / 2, r = w * 0.1f;
    al_draw_filled_rounded_rectangle(-hw + 3, -hh + 5, hw + 3, hh + 5, r, r, al_map_rgba(0, 0, 0, 90));
 
    if (anim > 0.5f) {   /* frente: fundo claro + foto do par (ou forma, se a foto faltar) */
        al_draw_filled_rounded_rectangle(-hw, -hh, hw, hh, r, r, al_map_rgb(255, 246, 253));
        al_draw_rounded_rectangle(-hw, -hh, hw, hh, r, r, COR_BORDA, 2);
 
        ALLEGRO_BITMAP *foto = g_fotos[(valor - 1) % MAX_FOTOS];
        if (foto != NULL) {      /* cabe dentro da carta, com margem, mantendo a proporção */
            float margem = w * 0.07f;
            float fw = (float) al_get_bitmap_width(foto), fh = (float) al_get_bitmap_height(foto);
            float escala = fminf((w - 2 * margem) / fw, (h - 2 * margem) / fh);
            al_draw_scaled_bitmap(foto, 0, 0, fw, fh, -fw * escala / 2, -fh * escala / 2,
                                  fw * escala, fh * escala, 0);
        } else {
            desenharForma(valor, (w < h ? w : h) * 0.28f);
        }
    } else {             /* verso: violeta com moldura turquesa e um losango amarelo */
        al_draw_filled_rounded_rectangle(-hw, -hh, hw, hh, r, r,
                                         hover ? al_map_rgb(146, 79, 238) : al_map_rgb(113, 58, 209));
        al_draw_rounded_rectangle(-hw, -hh, hw, hh, r, r, hover ? al_map_rgb(255, 255, 255) : COR_BORDA, 2);
        al_draw_rectangle(-hw + 7, -hh + 7, hw - 7, hh - 7, al_map_rgb(196, 163, 255), 1.5f);
        poligono(0, 0, w * 0.22f, 4, -PI / 2, COR_DESTAQUE);
    }
    usarIdentidade();
}
 
/* Calcula o tamanho das cartas para caber na área do tabuleiro e centraliza */
static Layout calcularLayout(const Cabecalho *info) {
    const float areaX = 40, areaY = 120, areaW = LARGURA - 80, areaH = ALTURA - 160;
    const float proporcao = 0.72f;   /* largura / altura da carta */
    Layout lay = { 0, 0, 0, 0, 10 };
 
    float maxW = (areaW - (info->colunas - 1) * lay.gap) / info->colunas;
    float maxH = (areaH - (info->linhas - 1) * lay.gap) / info->linhas;
 
    lay.h = maxH > 220 ? 220 : maxH;
    lay.w = lay.h * proporcao;
    if (lay.w > maxW) {              /* não coube na largura: limita por ela */
        lay.w = maxW;
        lay.h = lay.w / proporcao;
    }
    lay.x0 = areaX + (areaW - (info->colunas * lay.w + (info->colunas - 1) * lay.gap)) / 2;
    lay.y0 = areaY + (areaH - (info->linhas * lay.h + (info->linhas - 1) * lay.gap)) / 2;
    return lay;
}
 
/* Canto superior esquerdo da carta de índice idx */
static void posicaoCarta(const Layout *lay, const Cabecalho *info, int idx, float *x, float *y) {
    *x = lay->x0 + (idx % info->colunas) * (lay->w + lay->gap);
    *y = lay->y0 + (idx / info->colunas) * (lay->h + lay->gap);
}
 
/* Índice da carta sob o ponto (px, py), ou -1 */
static int cartaSobPonto(const Layout *lay, const Cabecalho *info, float px, float py) {
    for (int idx = 0; idx < info->total; idx++) {
        float x, y;
        posicaoCarta(lay, info, idx, &x, &y);
        if (dentro(px, py, x, y, lay->w, lay->h))
            return idx;
    }
    return -1;
}
 
/* ---- botões: a MESMA lista serve para desenhar e para detectar o clique ---- */
 
static void addBotao(Botao *b, int *n, int acao, const char *txt, float x, float y, float w, float h) {
    b[(*n)++] = (Botao){ acao, x, y, w, h, txt };
}
 
/* i-ésimo de k botões lado a lado dentro do painel */
static void botaoPainel(Botao *b, int *n, int i, int k, int acao, const char *txt) {
    float passo = PAINEL_W / (float) k;
    addBotao(b, n, acao, txt, PAINEL_X + i * passo + 20, PAINEL_Y + 170, passo - 40, 48);
}
 
/* Botão de 400x60 centralizado; 'y' avança para o próximo da coluna */
static void coluna(Botao *b, int *n, int acao, const char *txt, float *y) {
    addBotao(b, n, acao, txt, (LARGURA - 400) / 2, *y, 400, 60);
    *y += 80;
}
 
static int montarBotoes(const App *app, Botao *b) {
    int n = 0;
    float y;
 
    switch (app->tela) {
        case TELA_MENU:
            y = 340;
            coluna(b, &n, ACAO_NOVO, "Novo Jogo", &y);
            if (app->temSave)                       /* só aparece se existir jogo salvo */
                coluna(b, &n, ACAO_CARREGAR, "Carregar jogo", &y);
            coluna(b, &n, ACAO_SAIR, "Sair", &y);
            break;
 
        case TELA_QUANTIDADE:
            y = 250;
            coluna(b, &n, 18, "18 cartas", &y);
            coluna(b, &n, 20, "20 cartas", &y);
            coluna(b, &n, 22, "22 cartas", &y);
            coluna(b, &n, ACAO_VOLTAR, "Voltar", &y);
            break;
 
        case TELA_JOGO:
            if (app->painel == PAINEL_MENU) {
                botaoPainel(b, &n, 0, 3, ACAO_PAINEL_SALVAR, "Salvar");
                botaoPainel(b, &n, 1, 3, ACAO_PAINEL_SAIR,   "Sair");
                botaoPainel(b, &n, 2, 3, ACAO_CANCELAR,      "Cancelar");
            } else if (app->painel == PAINEL_SAIR) {
                botaoPainel(b, &n, 0, 2, ACAO_SAIR_SALVAR, "Salvar");
                botaoPainel(b, &n, 1, 2, ACAO_SAIR_NAO,    "Não salvar");
            } else {                                /* durante o jogo: só o botão Menu */
                addBotao(b, &n, ACAO_MENU, "Menu", LARGURA - 40 - 124, 24, 124, 40);
            }
            break;
 
        case TELA_FIM:
            y = 340;
            coluna(b, &n, ACAO_JOGAR_DE_NOVO, "Jogar novamente", &y);
            coluna(b, &n, ACAO_IR_MENU, "Menu inicial", &y);
            coluna(b, &n, ACAO_SAIR, "Sair", &y);
            break;
    }
    return n;
}
 
static void desenharBotao(const App *app, const Botao *b) {
    int hover = dentro(app->mx, app->my, b->x, b->y, b->w, b->h);
 
    al_draw_filled_rounded_rectangle(b->x + 2, b->y + 5, b->x + b->w + 2, b->y + b->h + 5,
                                     10, 10, al_map_rgba(0, 0, 0, 80));
    al_draw_filled_rounded_rectangle(b->x, b->y, b->x + b->w, b->y + b->h, 10, 10,
                                     hover ? al_map_rgb(202, 40, 142) : al_map_rgb(184, 34, 128));
    al_draw_rounded_rectangle(b->x, b->y, b->x + b->w, b->y + b->h, 10, 10, COR_ROSA, 2);
 
    float escala = (b->h >= 50) ? 3 : 2;
    texto(b->texto, b->x + b->w / 2, b->y + (b->h - al_get_font_line_height(g_fonte) * escala) / 2,
          escala, COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
}
 
/* ---- mensagens temporárias ---- */
 
static void setMensagem(App *app, const char *txt, ALLEGRO_COLOR cor, double segundos) {
    snprintf(app->msg, sizeof(app->msg), "%s", txt);
    app->msgCor = cor;
    app->msgAte = al_get_time() + segundos;
}
 
static void desenharMensagem(const App *app, float x, float y, int alinhamento) {
    if (al_get_time() < app->msgAte)
        texto(app->msg, x, y, 2, app->msgCor, alinhamento);
}
 
/* ---- telas ---- */
 
static void desenharTabuleiro(const App *app) {
    const Jogo *jogo = &app->jogo;
    const Cabecalho *info = &jogo->info;
    Layout lay = calcularLayout(info);
 
    /* só destaca a carta sob o mouse se o jogador puder clicar nela */
    int hover = (app->painel == PAINEL_NENHUM && jogo->segunda < 0) ? cartaSobPonto(&lay, info, app->mx, app->my) : -1;
 
    for (int idx = 0; idx < info->total; idx++) {
        const Carta *c = cartaIdx(jogo, idx);
        float x, y;
        posicaoCarta(&lay, info, idx, &x, &y);
 
        if (c->estado == ENCONTRADA)   /* carta removida: só uma moldura discreta */
            al_draw_rounded_rectangle(x, y, x + lay.w, y + lay.h, lay.w * 0.1f, lay.w * 0.1f,
                                      al_map_rgb(71, 43, 108), 1.5f);
        else
            desenharCarta(x + lay.w / 2, y + lay.h / 2, lay.w, lay.h, c->valor, jogo->anim[idx],
                          idx == hover && c->estado == OCULTA);
    }
}
 
static void desenharJogo(const App *app) {
    char buf[64];
 
    snprintf(buf, sizeof(buf), "Pontuação: %d", app->jogo.info.pontos);
    texto(buf, 40, 20, 3, COR_TEXTO, ALLEGRO_ALIGN_LEFT);
    snprintf(buf, sizeof(buf), "Pares: %d/%d", app->jogo.info.pares, app->jogo.info.total / 2);
    texto(buf, 40, 56, 2, COR_SUAVE, ALLEGRO_ALIGN_LEFT);
    desenharTabuleiro(app);
 
    if (app->painel == PAINEL_NENHUM) {
        desenharMensagem(app, 40, 86, ALLEGRO_ALIGN_LEFT);
        return;
    }
 
    /* painel (Menu ou "Deseja sair sem salvar?") por cima de tudo, com o fundo escurecido */
    al_draw_filled_rectangle(0, 0, LARGURA, ALTURA, al_map_rgba(0, 0, 0, 170));
    al_draw_filled_rounded_rectangle(PAINEL_X, PAINEL_Y, PAINEL_X + PAINEL_W, PAINEL_Y + PAINEL_H, 16, 16,
                                     al_map_rgb(65, 28, 108));
    al_draw_rounded_rectangle(PAINEL_X, PAINEL_Y, PAINEL_X + PAINEL_W, PAINEL_Y + PAINEL_H, 16, 16, COR_ROSA, 2);
    if (app->painel == PAINEL_MENU) {
        texto("Menu", LARGURA / 2, PAINEL_Y + 50, 4, COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
    } else {
        texto("Deseja sair sem salvar?", LARGURA / 2, PAINEL_Y + 30, 3, COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
        texto(app->sairDoPrograma ? "O programa será encerrado." : "Você voltará ao menu inicial.",
              LARGURA / 2, PAINEL_Y + 90, 2, COR_SUAVE, ALLEGRO_ALIGN_CENTRE);
    }
    desenharMensagem(app, LARGURA / 2, PAINEL_Y + 235, ALLEGRO_ALIGN_CENTRE);
}
 
/* Desenha um quadro completo */
static void desenhar(const App *app) {
    const float cx = LARGURA / 2;
    char buf[64];
 
    al_clear_to_color(COR_FUNDO);
 
    switch (app->tela) {
        case TELA_MENU:
            texto("JOGO DA MEMÓRIA", cx, 80, 6, COR_DESTAQUE, ALLEGRO_ALIGN_CENTRE);
            texto("Edição amigos - encontre todos os pares!", cx, 150, 2, COR_SUAVE, ALLEGRO_ALIGN_CENTRE);
            for (int k = 0; k < 5; k++)   /* cartas decorativas (viradas, mostram as fotos 1 a 5) */
                desenharCarta(cx + (k - 2) * 90, 250, 60, 84, k + 1, 1.0f, 0);
            break;
        case TELA_QUANTIDADE:
            texto("Quantas cartas?", cx, 100, 5, COR_DESTAQUE, ALLEGRO_ALIGN_CENTRE);
            texto("Escolha um número par de 18 a 22", cx, 180, 2, COR_SUAVE, ALLEGRO_ALIGN_CENTRE);
            break;
        case TELA_JOGO:
            desenharJogo(app);
            break;
        case TELA_FIM:
            texto("PARABÉNS!", cx, 100, 7, COR_OK, ALLEGRO_ALIGN_CENTRE);
            texto("Você encontrou todos os pares!", cx, 195, 2, COR_SUAVE, ALLEGRO_ALIGN_CENTRE);
            snprintf(buf, sizeof(buf), "Pontuação final: %d", app->jogo.info.pontos);
            texto(buf, cx, 240, 4, COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
            break;
    }
    if (app->tela != TELA_JOGO)
        desenharMensagem(app, cx, 640, ALLEGRO_ALIGN_CENTRE);
 
    /* botões por último: ficam por cima de tudo, inclusive da caixa de confirmação */
    Botao botoes[MAX_BOTOES];
    int n = montarBotoes(app, botoes);
    for (int i = 0; i < n; i++)
        desenharBotao(app, &botoes[i]);
}
 
/* ======================= 6. TURNO, AÇÕES E ENTRADA ======================= */
 
static void irParaMenu(App *app) {
    liberarJogo(&app->jogo);
    app->painel = PAINEL_NENHUM;
    app->tela = TELA_MENU;
    app->temSave = existeSave();
}
 
/* Resolve o par virado: acerto remove as cartas e soma pontos; erro desvira e tira pontos.
 * Também detecta o fim do jogo. */
static void resolverPar(App *app) {
    Jogo *jogo = &app->jogo;
    Carta *c1 = cartaIdx(jogo, jogo->primeira), *c2 = cartaIdx(jogo, jogo->segunda);
    char buf[32];
 
    if (c1->valor == c2->valor) {
        c1->estado = c2->estado = ENCONTRADA;
        jogo->info.pontos += PTS_ACERTO;
        jogo->info.pares++;
        snprintf(buf, sizeof(buf), "Par encontrado! +%d", PTS_ACERTO);
        setMensagem(app, buf, COR_OK, 1.2);
    } else {
        c1->estado = c2->estado = OCULTA;
        jogo->info.pontos -= PTS_ERRO;
        snprintf(buf, sizeof(buf), "Não é um par... -%d", PTS_ERRO);
        setMensagem(app, buf, COR_ERRO, 1.2);
    }
    jogo->primeira = jogo->segunda = -1;
    app->alterado = 1;                                /* jogada nova ainda não salva */
 
    if (jogo->info.pares == jogo->info.total / 2) {   /* achou todos: fim de jogo */
        app->tela = TELA_FIM;
        app->painel = PAINEL_NENHUM;
        app->msgAte = 0;
    }
}
 
/* Clique numa carta: 1ª carta só vira; 2ª carta vira e agenda a resolução do par */
static void selecionarCarta(App *app, int idx) {
    Jogo *jogo = &app->jogo;
    if (idx < 0 || jogo->segunda >= 0 || cartaIdx(jogo, idx)->estado != OCULTA)
        return;
 
    cartaIdx(jogo, idx)->estado = VIRADA;
    if (jogo->primeira < 0) {
        jogo->primeira = idx;
        return;
    }
    jogo->segunda = idx;
    int acertou = (cartaIdx(jogo, jogo->primeira)->valor == cartaIdx(jogo, idx)->valor);
    jogo->tempoResolver = al_get_time() + (acertou ? TEMPO_ACERTO : TEMPO_ERRO);
}
 
/* Chamada 60x por segundo: anima o giro das cartas e resolve o par quando o tempo acaba */
static void atualizar(App *app) {
    if (app->tela != TELA_JOGO)
        return;
    Jogo *jogo = &app->jogo;
 
    for (int idx = 0; idx < jogo->info.total; idx++) {
        float alvo = (cartaIdx(jogo, idx)->estado == VIRADA) ? 1.0f : 0.0f;
        float passo = 7.0f / (float) FPS;
        if (jogo->anim[idx] < alvo)
            jogo->anim[idx] = fminf(jogo->anim[idx] + passo, alvo);
        else
            jogo->anim[idx] = fmaxf(jogo->anim[idx] - passo, alvo);
    }
    if (jogo->segunda >= 0 && al_get_time() >= jogo->tempoResolver)
        resolverPar(app);
}
 
/* Botão Menu (ou ESC): abre o painel. Antes, fecha um par que esteja esperando. */
static void abrirMenuJogo(App *app) {
    if (app->jogo.segunda >= 0)
        resolverPar(app);
    if (app->tela == TELA_JOGO) {             /* (a última jogada pode ter terminado a partida) */
        app->painel = PAINEL_MENU;
        app->msgAte = 0;                      /* some o aviso da jogada: o painel começa limpo */
    }
}
 
/* "Sair" do painel do Menu: volta ao menu inicial.
 * Só pergunta "Deseja sair sem salvar?" se houve jogada desde o último salvamento. */
static void sairParaMenu(App *app) {
    if (app->alterado) {
        app->painel = PAINEL_SAIR;
        app->sairDoPrograma = 0;
        app->msgAte = 0;
    } else {
        irParaMenu(app);
    }
}
 
/* Fechar a janela (X): durante a partida, também só pergunta se houver jogada não salva. */
static void pedirFechar(App *app) {
    if (app->tela == TELA_JOGO && app->jogo.segunda >= 0)
        resolverPar(app);
    if (app->tela == TELA_JOGO && app->alterado) {
        app->painel = PAINEL_SAIR;
        app->sairDoPrograma = 1;
        app->msgAte = 0;
    } else {
        app->rodando = 0;
    }
}
 
/* Salva e mostra o resultado. 1 = salvou */
static int salvarComAviso(App *app) {
    if (salvarJogo(&app->jogo)) {
        app->temSave = 1;
        app->alterado = 0;
        setMensagem(app, "Jogo salvo!", COR_OK, 2);
        return 1;
    }
    setMensagem(app, "Erro ao salvar o jogo.", COR_ERRO, 3);
    return 0;
}
 
static void iniciarPartida(App *app, int total) {
    if (criarNovoJogo(&app->jogo, total)) {
        app->ultimoTotal = total;
        app->tela = TELA_JOGO;
        app->alterado = 0;
        app->msgAte = 0;
    } else {
        setMensagem(app, "Erro: memória insuficiente.", COR_ERRO, 3);
    }
}
 
static void executarAcao(App *app, int acao) {
    switch (acao) {
        case ACAO_NOVO:    app->tela = TELA_QUANTIDADE; break;
        case ACAO_VOLTAR:  app->tela = TELA_MENU;       break;
        case 18: case 20: case 22:
            iniciarPartida(app, acao);
            break;
 
        case ACAO_CARREGAR:
            if (carregarJogo(&app->jogo)) {
                app->ultimoTotal = app->jogo.info.total;
                app->tela = TELA_JOGO;
                app->alterado = 0;
                app->msgAte = 0;
            } else {
                app->temSave = existeSave();
                setMensagem(app, "Não foi possível carregar o jogo salvo.", COR_ERRO, 3);
            }
            break;
 
        case ACAO_MENU:  abrirMenuJogo(app); break;
        case ACAO_SAIR:  app->rodando = 0;   break;       /* só existe fora da partida */
 
        /* painel do Menu: Salvar salva e VOLTA PARA O JOGO */
        case ACAO_PAINEL_SALVAR:
            if (salvarComAviso(app))
                app->painel = PAINEL_NENHUM;
            break;
        case ACAO_PAINEL_SAIR: sairParaMenu(app); break;
        case ACAO_CANCELAR:    app->painel = PAINEL_NENHUM; break;
 
        /* "Deseja sair sem salvar?" */
        case ACAO_SAIR_SALVAR:
        case ACAO_SAIR_NAO:
            if (acao == ACAO_SAIR_SALVAR && !salvarComAviso(app))
                break;                                /* falhou ao salvar: continua no painel */
            if (app->sairDoPrograma)
                app->rodando = 0;
            else
                irParaMenu(app);
            break;
 
        case ACAO_JOGAR_DE_NOVO:
            liberarJogo(&app->jogo);
            iniciarPartida(app, app->ultimoTotal);
            if (app->tela != TELA_JOGO)           /* se falhou, volta ao menu */
                irParaMenu(app);
            break;
        case ACAO_IR_MENU: irParaMenu(app); break;
    }
}
 
static void tratarClique(App *app, float x, float y) {
    Botao botoes[MAX_BOTOES];
    int n = montarBotoes(app, botoes);
 
    for (int i = 0; i < n; i++) {
        if (dentro(x, y, botoes[i].x, botoes[i].y, botoes[i].w, botoes[i].h)) {
            executarAcao(app, botoes[i].acao);
            return;
        }
    }
    if (app->tela == TELA_JOGO && app->painel == PAINEL_NENHUM) {    /* não era botão: pode ser uma carta */
        Layout lay = calcularLayout(&app->jogo.info);
        selecionarCarta(app, cartaSobPonto(&lay, &app->jogo.info, x, y));
    }
}
 
static void tratarEsc(App *app) {
    switch (app->tela) {
        case TELA_MENU:       app->rodando = 0;      break;
        case TELA_QUANTIDADE: app->tela = TELA_MENU; break;
        case TELA_FIM:        irParaMenu(app);       break;
        case TELA_JOGO:                               /* ESC abre o Menu; dentro dos painéis, volta um passo */
            if (app->painel == PAINEL_NENHUM)
                abrirMenuJogo(app);
            else
                app->painel = (app->painel == PAINEL_MENU) ? PAINEL_NENHUM : PAINEL_MENU;
            break;
    }
}
 
/* ======================= 7. MAIN ======================= */
 
int main(int argc, char **argv) {
    (void) argc;     /* o Allegro exige main(argc, argv) para funcionar em todos os sistemas */
    (void) argv;
 
    /* ---- inicialização do Allegro (o addon de imagem lê os .png das fotos) ---- */
    if (!al_init() || !al_init_primitives_addon() || !al_init_font_addon() ||
        !al_init_image_addon() || !al_install_mouse() || !al_install_keyboard()) {
        fprintf(stderr, "Erro: falha ao inicializar o Allegro.\n");
        return 1;
    }
    al_set_new_display_option(ALLEGRO_SAMPLE_BUFFERS, 1, ALLEGRO_SUGGEST);   /* suavização, se der */
    al_set_new_display_option(ALLEGRO_SAMPLES, 4, ALLEGRO_SUGGEST);
 
    ALLEGRO_DISPLAY *display = al_create_display(LARGURA, ALTURA);
    ALLEGRO_TIMER *timer = al_create_timer(1.0 / FPS);
    ALLEGRO_EVENT_QUEUE *fila = al_create_event_queue();
    g_fonte = al_create_builtin_font();
 
    if (!display || !timer || !fila || !g_fonte) {
        fprintf(stderr, "Erro: falha ao criar janela, timer, fila de eventos ou fonte.\n");
        if (g_fonte)  al_destroy_font(g_fonte);
        if (fila)     al_destroy_event_queue(fila);
        if (timer)    al_destroy_timer(timer);
        if (display)  al_destroy_display(display);
        return 1;
    }
    al_set_window_title(display, "Jogo da Memória - Amigos");
 
    /* filtragem suave ao reduzir as fotos para o tamanho das cartas (vale para os bitmaps carregados depois) */
    al_set_new_bitmap_flags(al_get_new_bitmap_flags() | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
    carregarFotos();
 
    al_register_event_source(fila, al_get_display_event_source(display));
    al_register_event_source(fila, al_get_keyboard_event_source());
    al_register_event_source(fila, al_get_mouse_event_source());
    al_register_event_source(fila, al_get_timer_event_source(timer));
 
    /* ---- estado inicial ---- */
    srand((unsigned) time(NULL));
    App app;
    memset(&app, 0, sizeof(app));
    app.tela = TELA_MENU;
    app.rodando = 1;
    app.temSave = existeSave();
    app.mx = app.my = -100;
    app.msgCor = COR_TEXTO;
 
    al_start_timer(timer);
    int precisaDesenhar = 1;
 
    /* ---- laço principal: espera um evento, trata, e redesenha quando a fila esvazia ---- */
    while (app.rodando) {
        ALLEGRO_EVENT ev;
        al_wait_for_event(fila, &ev);
 
        switch (ev.type) {
            case ALLEGRO_EVENT_DISPLAY_CLOSE:
                pedirFechar(&app);
                break;
            case ALLEGRO_EVENT_KEY_DOWN:
                if (ev.keyboard.keycode == ALLEGRO_KEY_ESCAPE)
                    tratarEsc(&app);
                break;
            case ALLEGRO_EVENT_MOUSE_AXES:
                app.mx = (float) ev.mouse.x;
                app.my = (float) ev.mouse.y;
                break;
            case ALLEGRO_EVENT_MOUSE_BUTTON_DOWN:
                if (ev.mouse.button == 1) {           /* botão esquerdo */
                    app.mx = (float) ev.mouse.x;
                    app.my = (float) ev.mouse.y;
                    tratarClique(&app, app.mx, app.my);
                }
                break;
            case ALLEGRO_EVENT_TIMER:
                atualizar(&app);
                precisaDesenhar = 1;
                break;
        }
 
        if (precisaDesenhar && al_is_event_queue_empty(fila)) {
            desenhar(&app);
            al_flip_display();
            precisaDesenhar = 0;
        }
    }
 
    /* ---- limpeza (fotos antes de fechar o addon e a janela) ---- */
    liberarJogo(&app.jogo);
    liberarFotos();
    al_shutdown_image_addon();
    al_destroy_font(g_fonte);
    al_destroy_event_queue(fila);
    al_destroy_timer(timer);
    al_destroy_display(display);
    return 0;
}
 