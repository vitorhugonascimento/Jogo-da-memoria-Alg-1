/*
 * JOGO DA MEMÓRIA COM INTERFACE GRÁFICA (Allegro 5)
 * Algoritmos II - UTFPR Dois Vizinhos
 *
 * Tema: amigos do grupo (11 fotos na pasta imagens).
 * Compilar (Windows, GCC do MSYS2 UCRT64):
 *   gcc jogo_memoria_allegro.c -o jogo.exe -lallegro -lallegro_main
 *       -lallegro_font -lallegro_primitives -lallegro_image -lm
 *   (Digite o comando em uma única linha.)
 * Compilar (Linux):
 *   gcc jogo_memoria_allegro.c -o jogo_memoria_allegro \
 *       $(pkg-config --cflags --libs allegro-5 allegro_primitives-5 allegro_font-5 allegro_image-5) -lm
 *
 * Dependências: allegro, allegro_primitives, allegro_font e allegro_image
 * (a fonte usada é a embutida no próprio Allegro, não precisa de arquivo .ttf).
 *
 * Como jogar: clique em duas cartas por turno. Par igual = ganha pontos e as
 * cartas somem. Par diferente = perde pontos e as cartas desviram.
 * ESC volta/cancela. Os botões do topo salvam, voltam ao menu ou saem.
 *
 * O arquivo de save (jogo_salvo.bin) tem o mesmo formato da versão de terminal.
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

/* ------------------------- CONSTANTES ------------------------- */

#define JANELA_W 1000
#define JANELA_H 700
#define FPS      60.0
#define PI       3.14159265f

#define ARQUIVO_SAVE "jogo_salvo.bin"
#define PTS_ACERTO   10   /* pontos ganhos ao acertar um par */
#define PTS_ERRO     2    /* pontos perdidos ao errar        */

#define TEMPO_ACERTO 0.8  /* segundos mostrando um par certo   */
#define TEMPO_ERRO   1.2  /* segundos mostrando um par errado  */

/* Estados possíveis de uma carta */
#define OCULTA      0     /* virada para baixo                      */
#define VIRADA      1     /* virada para cima (só durante o turno)   */
#define ENCONTRADA  2     /* par encontrado, removida do jogo        */

/* Cores usadas na interface */
#define COR_FUNDO   al_map_rgb(37, 16, 68)
#define COR_TEXTO   al_map_rgb(255, 250, 255)
#define COR_SUAVE   al_map_rgb(232, 200, 255)
#define COR_OK      al_map_rgb(104, 245, 160)
#define COR_ERRO    al_map_rgb(255, 113, 130)

/* Posição/tamanho do painel de confirmação (caixa "Salvar antes de sair?") */
#define PAINEL_X 150
#define PAINEL_Y 230
#define PAINEL_W 700
#define PAINEL_H 270

#define MAX_BOTOES 8
#define MAX_FOTOS 11

/* ------------------------- TIPOS ------------------------- */

/* Uma carta do tabuleiro */
typedef struct {
    int valor;   /* identifica o par (1, 2, 3...). Cartas iguais têm o mesmo valor */
    int estado;  /* OCULTA, VIRADA ou ENCONTRADA */
} Carta;

/* Dados gerais da partida. É a primeira coisa gravada no arquivo binário. */
typedef struct {
    int total;    /* quantidade de cartas  */
    int linhas;   /* linhas da matriz      */
    int colunas;  /* colunas da matriz     */
    int pontos;   /* pontuação atual       */
    int pares;    /* pares já encontrados  */
} Cabecalho;

/* Jogo completo. Os campos abaixo da matriz são só da parte visual/turno
 * e NÃO são gravados no arquivo. */
typedef struct {
    Cabecalho info;
    Carta **matriz;     /* matriz dinâmica de cartas                     */
    float *anim;        /* vetor dinâmico: 0 = de costas, 1 = de frente  */
    int primeira;       /* índice da 1ª carta virada no turno (-1 = nenhuma) */
    int segunda;        /* índice da 2ª carta virada (-1 = nenhuma)      */
    int aguardando;     /* 1 = as duas cartas estão viradas esperando o tempo acabar */
    double tempoResolver; /* instante em que o par é resolvido           */
} Jogo;

typedef enum { TELA_MENU, TELA_QUANTIDADE, TELA_JOGO, TELA_FIM } Tela;
typedef enum { DEST_MENU, DEST_SAIR } Destino;

/* Ações que um botão pode disparar */
typedef enum {
    ACAO_NOVO = 1, ACAO_CARREGAR, ACAO_SAIR,
    ACAO_Q18, ACAO_Q20, ACAO_Q22, ACAO_VOLTAR,
    ACAO_SALVAR, ACAO_MENU,
    ACAO_CONF_SALVAR, ACAO_CONF_NAO, ACAO_CONF_CANCELAR,
    ACAO_JOGAR_DE_NOVO, ACAO_FIM_MENU
} Acao;

/* Estado geral do programa */
typedef struct {
    Tela tela;
    Jogo jogo;
    int rodando;
    int temSave;        /* guarda se existe arquivo de save (evita abrir o arquivo todo frame) */
    int confirmando;    /* 1 = caixa "salvar antes de sair?" aberta */
    Destino destino;    /* para onde ir depois da confirmação       */
    int ultimoTotal;    /* quantidade de cartas da última partida (p/ jogar de novo) */
    float mx, my;       /* posição do mouse                         */
    char msg[64];       /* mensagem temporária na tela              */
    ALLEGRO_COLOR msgCor;
    double msgAte;
} App;

/* Botão desenhado na tela */
typedef struct {
    int id;
    float x, y, w, h;
    const char *texto;
} Botao;

/* Posição e tamanho das cartas na tela */
typedef struct {
    float x0, y0;   /* canto superior esquerdo do tabuleiro */
    float w, h;     /* tamanho de cada carta                */
    float gap;      /* espaço entre cartas                  */
} Layout;

static ALLEGRO_FONT *g_fonte = NULL;   /* fonte embutida do Allegro */
/* Um ponteiro para cada foto. Cartas com o mesmo valor usam a mesma imagem. */
static ALLEGRO_BITMAP *g_fotos[MAX_FOTOS] = { NULL };

/* Carrega as imagens uma única vez, depois de criar a janela. */
static void carregarFotos(void) {
    char caminho[64];
    for (int i = 0; i < MAX_FOTOS; i++) {
        snprintf(caminho, sizeof(caminho), "imagens/foto%02d.png", i + 1);
        g_fotos[i] = al_load_bitmap(caminho);
        if (g_fotos[i] == NULL)
            fprintf(stderr, "Aviso: não foi possível carregar %s. Usando forma geométrica.\n", caminho);
    }
}

/* Libera as imagens antes de destruir a janela do Allegro. */
static void liberarFotos(void) {
    for (int i = 0; i < MAX_FOTOS; i++) {
        if (g_fotos[i] != NULL) {
            al_destroy_bitmap(g_fotos[i]);
            g_fotos[i] = NULL;
        }
    }
}

/* ------------------------- MATRIZ DINÂMICA ------------------------- */

/* Aloca matriz linhas x colunas: vetor de ponteiros + uma linha por vez.
 * Se algo falhar, libera o que já alocou e retorna NULL. */
Carta **alocarMatriz(int linhas, int colunas) {
    Carta **m = (Carta **) malloc(linhas * sizeof(Carta *));
    if (m == NULL)
        return NULL;

    for (int i = 0; i < linhas; i++) {
        m[i] = (Carta *) calloc(colunas, sizeof(Carta));
        if (m[i] == NULL) {
            for (int j = 0; j < i; j++)
                free(m[j]);
            free(m);
            return NULL;
        }
    }
    return m;
}

void liberarMatriz(Carta **m, int linhas) {
    if (m == NULL)
        return;
    for (int i = 0; i < linhas; i++)
        free(m[i]);
    free(m);
}

/* Libera tudo que o jogo alocou e deixa os ponteiros em NULL */
void liberarJogo(Jogo *jogo) {
    liberarMatriz(jogo->matriz, jogo->info.linhas);
    free(jogo->anim);
    jogo->matriz = NULL;
    jogo->anim = NULL;
}

/* ------------------------- LÓGICA DO JOGO ------------------------- */

/* Define as dimensões da matriz para cada quantidade permitida.
 * Devolve 0 x 0 se a quantidade for inválida. */
void calcularDimensoes(int total, int *linhas, int *colunas) {
    switch (total) {
        case 18: *linhas = 3; *colunas = 6;  break;
        case 20: *linhas = 4; *colunas = 5;  break;
        case 22: *linhas = 2; *colunas = 11; break;
        default: *linhas = 0; *colunas = 0;  break;
    }
}

/* Acessa uma carta pelo índice linear (0..total-1) */
Carta *cartaIdx(Jogo *jogo, int idx) {
    return &jogo->matriz[idx / jogo->info.colunas][idx % jogo->info.colunas];
}

/* Cria um novo jogo: aloca, sorteia e distribui as cartas. 1 = ok, 0 = erro */
int criarNovoJogo(Jogo *jogo, int total) {
    int linhas, colunas;
    calcularDimensoes(total, &linhas, &colunas);
    if (linhas == 0)
        return 0;

    /* Baralho temporário: 1,1,2,2,3,3,... */
    int *baralho = (int *) malloc(total * sizeof(int));
    if (baralho == NULL)
        return 0;
    for (int i = 0; i < total; i++)
        baralho[i] = i / 2 + 1;

    /* Embaralha (Fisher-Yates) */
    for (int i = total - 1; i > 0; i--) {
        int k = rand() % (i + 1);
        int tmp = baralho[i];
        baralho[i] = baralho[k];
        baralho[k] = tmp;
    }

    jogo->matriz = alocarMatriz(linhas, colunas);
    jogo->anim = (float *) calloc(total, sizeof(float));   /* tudo 0 = de costas */
    if (jogo->matriz == NULL || jogo->anim == NULL) {
        free(baralho);
        liberarMatriz(jogo->matriz, linhas);
        free(jogo->anim);
        jogo->matriz = NULL;
        jogo->anim = NULL;
        return 0;
    }

    for (int i = 0; i < total; i++) {
        Carta *c = &jogo->matriz[i / colunas][i % colunas];
        c->valor  = baralho[i];
        c->estado = OCULTA;
    }
    free(baralho);

    jogo->info.total   = total;
    jogo->info.linhas  = linhas;
    jogo->info.colunas = colunas;
    jogo->info.pontos  = 0;
    jogo->info.pares   = 0;
    jogo->primeira = -1;
    jogo->segunda = -1;
    jogo->aguardando = 0;
    jogo->tempoResolver = 0;
    return 1;
}

/* ------------------------- ARQUIVO BINÁRIO ------------------------- */

int existeSave(void) {
    FILE *f = fopen(ARQUIVO_SAVE, "rb");
    if (f == NULL)
        return 0;
    fclose(f);
    return 1;
}

/* Grava o cabeçalho e depois a matriz, linha por linha.
 * Se houver uma carta virada no meio do turno, ela é gravada como OCULTA
 * (senão, ao carregar, ficaria uma carta "presa" virada). */
int salvarJogo(const Jogo *jogo) {
    int colunas = jogo->info.colunas;
    Carta *linha = (Carta *) malloc(colunas * sizeof(Carta));
    if (linha == NULL)
        return 0;

    /* Só abre o arquivo depois de conseguir alocar a memória necessária. */
    FILE *f = fopen(ARQUIVO_SAVE, "wb");
    if (f == NULL) {
        free(linha);
        return 0;
    }

    int ok = (fwrite(&jogo->info, sizeof(Cabecalho), 1, f) == 1);
    for (int i = 0; ok && i < jogo->info.linhas; i++) {
        memcpy(linha, jogo->matriz[i], colunas * sizeof(Carta));
        for (int j = 0; j < colunas; j++)
            if (linha[j].estado == VIRADA)
                linha[j].estado = OCULTA;
        ok = (fwrite(linha, sizeof(Carta), colunas, f) == (size_t) colunas);
    }

    free(linha);
    /* fclose também grava os dados que ainda estão no buffer do arquivo.
     * Se essa gravação falhar, não podemos informar que o jogo foi salvo. */
    if (fclose(f) != 0)
        ok = 0;
    return ok;
}

/* Lê e VALIDA o arquivo (cabeçalho coerente, valores e estados válidos) e
 * reconstrói a matriz dinâmica. Retorna 1 em caso de sucesso. */
int carregarJogo(Jogo *jogo) {
    FILE *f = fopen(ARQUIVO_SAVE, "rb");
    if (f == NULL)
        return 0;

    Cabecalho cab;
    if (fread(&cab, sizeof(Cabecalho), 1, f) != 1) {
        fclose(f);
        return 0;
    }

    int l, c;
    calcularDimensoes(cab.total, &l, &c);
    if (l == 0 || l != cab.linhas || c != cab.colunas ||
        cab.pares < 0 || cab.pares >= cab.total / 2) {
        fclose(f);
        return 0;
    }

    Carta **m = alocarMatriz(cab.linhas, cab.colunas);
    float *anim = (float *) calloc(cab.total, sizeof(float));
    if (m == NULL || anim == NULL) {
        liberarMatriz(m, cab.linhas);
        free(anim);
        fclose(f);
        return 0;
    }

    int encontradas = 0, valido = 1;
    /* Conta as cartas de cada valor e quantas já foram encontradas.
     * A posição 0 do vetor não é usada: os valores vão de 1 a 11. */
    int quantidade[MAX_FOTOS + 1] = {0};
    int encontradasPorValor[MAX_FOTOS + 1] = {0};
    for (int i = 0; valido && i < cab.linhas; i++) {
        if (fread(m[i], sizeof(Carta), cab.colunas, f) != (size_t) cab.colunas) {
            valido = 0;
            break;
        }
        for (int j = 0; j < cab.colunas; j++) {
            Carta *k = &m[i][j];
            if (k->valor < 1 || k->valor > cab.total / 2 ||
                k->estado < OCULTA || k->estado > ENCONTRADA) {
                valido = 0;
                break;
            }
            quantidade[k->valor]++;
            if (k->estado == VIRADA)
                k->estado = OCULTA;
            if (k->estado == ENCONTRADA) {
                encontradas++;
                encontradasPorValor[k->valor]++;
            }
        }
    }
    fclose(f);

    /* Cada valor deve aparecer exatamente duas vezes. Um par encontrado
     * também precisa ter as duas cartas encontradas, nunca apenas uma. */
    for (int valor = 1; valido && valor <= cab.total / 2; valor++) {
        if (quantidade[valor] != 2 || encontradasPorValor[valor] == 1)
            valido = 0;
    }

    if (!valido || encontradas != 2 * cab.pares) {
        liberarMatriz(m, cab.linhas);
        free(anim);
        return 0;
    }

    jogo->info = cab;
    jogo->matriz = m;
    jogo->anim = anim;
    jogo->primeira = -1;
    jogo->segunda = -1;
    jogo->aguardando = 0;
    jogo->tempoResolver = 0;
    return 1;
}

/* ------------------------- DESENHO: BASE ------------------------- */

/* Volta a transformação para "sem transformação" */
static void usarIdentidade(void) {
    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_use_transform(&t);
}

/* Desenha texto ampliado. A fonte embutida é pequena (8 px), então
 * desenhamos em escala usando uma transformação.
 * (x, y) = canto superior esquerdo (ou centro/direita, conforme 'alinhamento') */
static void texto(const char *s, float x, float y, float escala,
                  ALLEGRO_COLOR cor, int alinhamento) {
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

/* Desenha um polígono regular preenchido, em "leque" de triângulos a partir
 * do centro (al_draw_filled_triangle funciona em qualquer sentido de giro). */
static void poligono(float cx, float cy, float raio, int lados, float rot, ALLEGRO_COLOR cor) {
    for (int i = 0; i < lados; i++) {
        float a1 = rot + 2 * PI * i / lados;
        float a2 = rot + 2 * PI * (i + 1) / lados;
        al_draw_filled_triangle(cx, cy,
                                cx + raio * cosf(a1), cy + raio * sinf(a1),
                                cx + raio * cosf(a2), cy + raio * sinf(a2), cor);
    }
}

/* Cada valor (1..11) tem uma cor própria... */
static ALLEGRO_COLOR corDoValor(int valor) {
    static const unsigned char paleta[11][3] = {
        {231, 76, 60},  {52, 152, 219}, {39, 174, 96},  {241, 196, 15},
        {155, 89, 182}, {230, 126, 34}, {26, 188, 156}, {233, 30, 99},
        {121, 85, 72},  {96, 125, 139}, {139, 195, 74}
    };
    int i = (valor - 1) % 11;
    return al_map_rgb(paleta[i][0], paleta[i][1], paleta[i][2]);
}

/* ...e uma forma própria, desenhada em volta da origem (0,0) */
static void desenharForma(int valor, float r) {
    ALLEGRO_COLOR cor = corDoValor(valor);
    switch ((valor - 1) % 11) {
        case 0:  al_draw_filled_circle(0, 0, r, cor); break;
        case 1:  al_draw_filled_rectangle(-r * 0.85f, -r * 0.85f, r * 0.85f, r * 0.85f, cor); break;
        case 2:  poligono(0, r * 0.1f, r * 1.15f, 3, -PI / 2, cor); break;
        case 3:  poligono(0, 0, r * 1.2f, 4, -PI / 2, cor); break;
        case 4:  al_draw_circle(0, 0, r * 0.78f, cor, r * 0.38f); break;
        case 5:  al_draw_filled_rectangle(-r * 0.3f, -r, r * 0.3f, r, cor);
                 al_draw_filled_rectangle(-r, -r * 0.3f, r, r * 0.3f, cor); break;
        case 6:  poligono(0, 0, r, 6, 0, cor); break;
        case 7: {  /* estrela de 5 pontas: raio alterna entre r e 0.5r, em leque a partir do centro */
            for (int i = 0; i < 10; i++) {
                float r1 = (i % 2 == 0) ? r * 1.15f : r * 0.5f;
                float r2 = (i % 2 == 0) ? r * 0.5f : r * 1.15f;
                float a1 = -PI / 2 + i * PI / 5, a2 = -PI / 2 + (i + 1) * PI / 5;
                al_draw_filled_triangle(0, 0, r1 * cosf(a1), r1 * sinf(a1),
                                        r2 * cosf(a2), r2 * sinf(a2), cor);
            }
            break;
        }
        case 8:  poligono(0, 0, r * 1.1f, 5, -PI / 2, cor); break;
        case 9:  al_draw_line(-r, -r, r, r, cor, r * 0.4f);
                 al_draw_line(-r, r, r, -r, cor, r * 0.4f); break;
        default: al_draw_filled_pieslice(0, 0, r, 0.6f, 2 * PI - 1.2f, cor); break;
    }
}

/* Desenha uma carta centrada em (cx, cy). 'anim' vai de 0 (costas) a 1 (frente).
 * O efeito de "virar" é feito escalando a largura com |cos(PI * anim)|. */
static void desenharCarta(float cx, float cy, float w, float h,
                          int valor, float anim, int hover) {
    float sx = fabsf(cosf(PI * anim));
    if (sx < 0.03f)
        sx = 0.03f;

    ALLEGRO_TRANSFORM t;
    al_identity_transform(&t);
    al_scale_transform(&t, sx, 1.0f);
    al_translate_transform(&t, cx, cy);
    al_use_transform(&t);

    float hw = w / 2, hh = h / 2, r = w * 0.1f;

    /* sombra */
    al_draw_filled_rounded_rectangle(-hw + 3, -hh + 5, hw + 3, hh + 5, r, r,
                                     al_map_rgba(0, 0, 0, 90));

    if (anim > 0.5f) {
        /* frente: fundo claro + foto correspondente ao valor da carta */
        al_draw_filled_rounded_rectangle(-hw, -hh, hw, hh, r, r, al_map_rgb(255, 246, 253));
        al_draw_rounded_rectangle(-hw, -hh, hw, hh, r, r, al_map_rgb(89, 245, 228), 2);
        /* Os valores vão de 1 a 11; os índices do vetor vão de 0 a 10. */
        ALLEGRO_BITMAP *foto = g_fotos[valor - 1];
        if (foto != NULL) {
            /* Deixa uma pequena moldura e mantém a proporção da imagem. */
            float margem = w * 0.07f;
            float fw = (float) al_get_bitmap_width(foto);
            float fh = (float) al_get_bitmap_height(foto);
            float escala = fminf((w - 2 * margem) / fw, (h - 2 * margem) / fh);
            float largura = fw * escala, altura = fh * escala;
            al_draw_scaled_bitmap(foto, 0, 0, fw, fh,
                                  -largura / 2, -altura / 2, largura, altura, 0);
        } else {
            /* Se faltar uma foto, o jogo continua usando a forma original. */
            desenharForma(valor, (w < h ? w : h) * 0.28f);
        }
    } else {
        /* verso: violeta com moldura turquesa e losango amarelo */
        ALLEGRO_COLOR fundo = hover ? al_map_rgb(146, 79, 238) : al_map_rgb(113, 58, 209);
        al_draw_filled_rounded_rectangle(-hw, -hh, hw, hh, r, r, fundo);
        al_draw_rounded_rectangle(-hw, -hh, hw, hh, r, r,
                                  hover ? al_map_rgb(255, 255, 255) : al_map_rgb(89, 245, 228), 2);
        al_draw_rectangle(-hw + 7, -hh + 7, hw - 7, hh - 7, al_map_rgb(196, 163, 255), 1.5f);
        poligono(0, 0, w * 0.22f, 4, -PI / 2, al_map_rgb(255, 219, 87));
    }
    usarIdentidade();
}

/* ------------------------- LAYOUT DO TABULEIRO ------------------------- */

/* Calcula o tamanho das cartas para caber na área do tabuleiro e centraliza */
static void calcularLayout(const Cabecalho *info, Layout *lay) {
    const float areaX = 40, areaY = 120;
    const float areaW = JANELA_W - 80, areaH = JANELA_H - 120 - 40;
    const float proporcao = 0.72f;   /* largura / altura da carta */

    lay->gap = 10;
    float maxW = (areaW - (info->colunas - 1) * lay->gap) / info->colunas;
    float maxH = (areaH - (info->linhas - 1) * lay->gap) / info->linhas;

    float h = maxH;
    if (h > 220) h = 220;
    float w = h * proporcao;
    if (w > maxW) {          /* se não couber na largura, limita pela largura */
        w = maxW;
        h = w / proporcao;
    }
    lay->w = w;
    lay->h = h;

    float totalW = info->colunas * w + (info->colunas - 1) * lay->gap;
    float totalH = info->linhas * h + (info->linhas - 1) * lay->gap;
    lay->x0 = areaX + (areaW - totalW) / 2;
    lay->y0 = areaY + (areaH - totalH) / 2;
}

/* Centro da carta de índice idx */
static void centroDaCarta(const Layout *lay, const Cabecalho *info, int idx,
                          float *cx, float *cy) {
    int i = idx / info->colunas, j = idx % info->colunas;
    *cx = lay->x0 + j * (lay->w + lay->gap) + lay->w / 2;
    *cy = lay->y0 + i * (lay->h + lay->gap) + lay->h / 2;
}

/* Índice da carta sob o ponto (px, py), ou -1 se não houver */
static int cartaSobPonto(const Layout *lay, const Cabecalho *info, float px, float py) {
    for (int idx = 0; idx < info->total; idx++) {
        float cx, cy;
        centroDaCarta(lay, info, idx, &cx, &cy);
        if (dentro(px, py, cx - lay->w / 2, cy - lay->h / 2, lay->w, lay->h))
            return idx;
    }
    return -1;
}

/* ------------------------- BOTÕES ------------------------- */

/* Monta a lista de botões da tela atual. Serve tanto para desenhar quanto
 * para detectar cliques (assim as posições nunca ficam desencontradas). */
static int montarBotoes(const App *app, Botao *b) {
    int n = 0;
    float bw, bh, x, y;

    switch (app->tela) {
        case TELA_MENU:
            bw = 340; bh = 60; x = (JANELA_W - bw) / 2; y = 340;
            b[n++] = (Botao){ ACAO_NOVO, x, y, bw, bh, "Novo Jogo" };
            y += 80;
            if (app->temSave) {   /* "Carregar jogo" só aparece se existir save */
                b[n++] = (Botao){ ACAO_CARREGAR, x, y, bw, bh, "Carregar jogo" };
                y += 80;
            }
            b[n++] = (Botao){ ACAO_SAIR, x, y, bw, bh, "Sair" };
            break;

        case TELA_QUANTIDADE:
            bw = 340; bh = 60; x = (JANELA_W - bw) / 2; y = 250;
            b[n++] = (Botao){ ACAO_Q18, x, y,       bw, bh, "18 cartas" };
            b[n++] = (Botao){ ACAO_Q20, x, y + 80,  bw, bh, "20 cartas" };
            b[n++] = (Botao){ ACAO_Q22, x, y + 160, bw, bh, "22 cartas" };
            b[n++] = (Botao){ ACAO_VOLTAR, x, y + 260, bw, bh, "Voltar" };
            break;

        case TELA_JOGO:
            if (app->confirmando) {
                bw = 200; bh = 48; y = PAINEL_Y + 170;
                x = PAINEL_X + (PAINEL_W - 3 * bw) / 4;
                float passo = bw + (PAINEL_W - 3 * bw) / 4;
                b[n++] = (Botao){ ACAO_CONF_SALVAR,   x,             y, bw, bh, "Salvar" };
                b[n++] = (Botao){ ACAO_CONF_NAO,      x + passo,     y, bw, bh, "Não salvar" };
                b[n++] = (Botao){ ACAO_CONF_CANCELAR, x + 2 * passo, y, bw, bh, "Cancelar" };
            } else {
                bw = 124; bh = 40; y = 24;
                x = JANELA_W - 40 - 3 * bw - 2 * 12;
                b[n++] = (Botao){ ACAO_SALVAR, x,                y, bw, bh, "Salvar" };
                b[n++] = (Botao){ ACAO_MENU,   x + bw + 12,      y, bw, bh, "Menu" };
                b[n++] = (Botao){ ACAO_SAIR,   x + 2 * (bw + 12), y, bw, bh, "Sair" };
            }
            break;

        case TELA_FIM:
            bw = 400; bh = 60; x = (JANELA_W - bw) / 2; y = 340;
            b[n++] = (Botao){ ACAO_JOGAR_DE_NOVO, x, y,       bw, bh, "Jogar novamente" };
            b[n++] = (Botao){ ACAO_FIM_MENU,      x, y + 80,  bw, bh, "Menu inicial" };
            b[n++] = (Botao){ ACAO_SAIR,          x, y + 160, bw, bh, "Sair" };
            break;
    }
    return n;
}

static void desenharBotao(const App *app, const Botao *b) {
    int hover = dentro(app->mx, app->my, b->x, b->y, b->w, b->h);
    ALLEGRO_COLOR fundo = hover ? al_map_rgb(202, 40, 142) : al_map_rgb(184, 34, 128);

    al_draw_filled_rounded_rectangle(b->x + 2, b->y + 5, b->x + b->w + 2, b->y + b->h + 5,
                                     10, 10, al_map_rgba(0, 0, 0, 80));
    al_draw_filled_rounded_rectangle(b->x, b->y, b->x + b->w, b->y + b->h, 10, 10, fundo);
    al_draw_rounded_rectangle(b->x, b->y, b->x + b->w, b->y + b->h, 10, 10,
                              al_map_rgb(255, 133, 207), 2);

    float escala = (b->h >= 50) ? 3 : 2;
    float alt = al_get_font_line_height(g_fonte) * escala;
    texto(b->texto, b->x + b->w / 2, b->y + (b->h - alt) / 2, escala,
          COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
}

/* ------------------------- MENSAGENS ------------------------- */

static void setMensagem(App *app, const char *txt, ALLEGRO_COLOR cor, double segundos) {
    snprintf(app->msg, sizeof(app->msg), "%s", txt);
    app->msgCor = cor;
    app->msgAte = al_get_time() + segundos;
}

static void desenharMensagem(const App *app, float x, float y, int alinhamento) {
    if (al_get_time() < app->msgAte)
        texto(app->msg, x, y, 2, app->msgCor, alinhamento);
}

/* ------------------------- DESENHO DAS TELAS ------------------------- */

static void desenharTabuleiro(const App *app) {
    const Jogo *jogo = &app->jogo;
    const Cabecalho *info = &jogo->info;
    Layout lay;
    calcularLayout(info, &lay);

    /* Carta sob o mouse (só destaca se o jogador puder clicar nela) */
    int hover = -1;
    if (!app->confirmando && !jogo->aguardando)
        hover = cartaSobPonto(&lay, info, app->mx, app->my);

    for (int idx = 0; idx < info->total; idx++) {
        const Carta *c = &jogo->matriz[idx / info->colunas][idx % info->colunas];
        float cx, cy;
        centroDaCarta(&lay, info, idx, &cx, &cy);

        if (c->estado == ENCONTRADA) {
            /* carta removida: só uma moldura bem discreta no lugar */
            al_draw_rounded_rectangle(cx - lay.w / 2, cy - lay.h / 2,
                                      cx + lay.w / 2, cy + lay.h / 2,
                                      lay.w * 0.1f, lay.w * 0.1f,
                                      al_map_rgb(71, 43, 108), 1.5f);
        } else {
            desenharCarta(cx, cy, lay.w, lay.h, c->valor, jogo->anim[idx],
                          idx == hover && c->estado == OCULTA);
        }
    }
}

static void desenharMenu(const App *app) {
    texto("JOGO DA MEMÓRIA", JANELA_W / 2, 80, 6, al_map_rgb(255, 219, 87), ALLEGRO_ALIGN_CENTRE);
    texto("Edição amigos - encontre todos os pares!", JANELA_W / 2, 150, 2, COR_SUAVE, ALLEGRO_ALIGN_CENTRE);
    for (int k = 0; k < 5; k++)   /* cartas decorativas */
        desenharCarta(JANELA_W / 2 + (k - 2) * 90, 250, 60, 84, k + 1, 1.0f, 0);
    desenharMensagem(app, JANELA_W / 2, 640, ALLEGRO_ALIGN_CENTRE);
}

static void desenharQuantidade(const App *app) {
    texto("Quantas cartas?", JANELA_W / 2, 100, 5, al_map_rgb(255, 219, 87), ALLEGRO_ALIGN_CENTRE);
    texto("Escolha um número par de 18 a 22", JANELA_W / 2, 180, 2, COR_SUAVE,
          ALLEGRO_ALIGN_CENTRE);
    desenharMensagem(app, JANELA_W / 2, 640, ALLEGRO_ALIGN_CENTRE);
}

static void desenharFim(const App *app) {
    char buf[64];
    texto("PARABÉNS!", JANELA_W / 2, 100, 7, COR_OK, ALLEGRO_ALIGN_CENTRE);
    texto("Você encontrou todos os pares!", JANELA_W / 2, 195, 2, COR_SUAVE,
          ALLEGRO_ALIGN_CENTRE);
    snprintf(buf, sizeof(buf), "Pontuação final: %d", app->jogo.info.pontos);
    texto(buf, JANELA_W / 2, 240, 4, COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
    desenharMensagem(app, JANELA_W / 2, 640, ALLEGRO_ALIGN_CENTRE);
}

static void desenharJogo(const App *app) {
    char buf[64];

    snprintf(buf, sizeof(buf), "Pontuação: %d", app->jogo.info.pontos);
    texto(buf, 40, 20, 3, COR_TEXTO, ALLEGRO_ALIGN_LEFT);
    snprintf(buf, sizeof(buf), "Pares: %d/%d", app->jogo.info.pares, app->jogo.info.total / 2);
    texto(buf, 40, 56, 2, COR_SUAVE, ALLEGRO_ALIGN_LEFT);

    desenharTabuleiro(app);

    if (!app->confirmando) {
        desenharMensagem(app, 40, 86, ALLEGRO_ALIGN_LEFT);
        return;
    }

    /* Caixa de confirmação por cima de tudo, com o fundo escurecido */
    al_draw_filled_rectangle(0, 0, JANELA_W, JANELA_H, al_map_rgba(0, 0, 0, 170));
    al_draw_filled_rounded_rectangle(PAINEL_X, PAINEL_Y, PAINEL_X + PAINEL_W,
                                     PAINEL_Y + PAINEL_H, 16, 16, al_map_rgb(65, 28, 108));
    al_draw_rounded_rectangle(PAINEL_X, PAINEL_Y, PAINEL_X + PAINEL_W,
                              PAINEL_Y + PAINEL_H, 16, 16, al_map_rgb(255, 133, 207), 2);
    texto("Salvar o jogo?", JANELA_W / 2, PAINEL_Y + 30, 3, COR_TEXTO, ALLEGRO_ALIGN_CENTRE);
    texto(app->destino == DEST_MENU ? "Você voltará ao menu inicial."
                                    : "O programa será encerrado.",
          JANELA_W / 2, PAINEL_Y + 90, 2, COR_SUAVE, ALLEGRO_ALIGN_CENTRE);
    desenharMensagem(app, JANELA_W / 2, PAINEL_Y + 235, ALLEGRO_ALIGN_CENTRE);
}

/* Desenha um quadro completo */
static void desenhar(const App *app) {
    al_clear_to_color(COR_FUNDO);

    switch (app->tela) {
        case TELA_MENU:       desenharMenu(app);       break;
        case TELA_QUANTIDADE: desenharQuantidade(app); break;
        case TELA_JOGO:       desenharJogo(app);       break;
        case TELA_FIM:        desenharFim(app);        break;
    }

    /* Botões por último (ficam por cima, inclusive da caixa de confirmação) */
    Botao botoes[MAX_BOTOES];
    int n = montarBotoes(app, botoes);
    for (int i = 0; i < n; i++)
        desenharBotao(app, &botoes[i]);
}

/* ------------------------- REGRAS DO TURNO ------------------------- */

/* Volta ao menu inicial, liberando a partida que estava na memória */
static void irParaMenu(App *app) {
    liberarJogo(&app->jogo);
    app->confirmando = 0;
    app->tela = TELA_MENU;
    app->temSave = existeSave();
}

/* Resolve o par virado: acerto remove as cartas e soma pontos,
 * erro desvira as cartas e tira pontos. Também detecta o fim do jogo. */
static void resolverPar(App *app) {
    Jogo *jogo = &app->jogo;
    Carta *c1 = cartaIdx(jogo, jogo->primeira);
    Carta *c2 = cartaIdx(jogo, jogo->segunda);

    if (c1->valor == c2->valor) {
        c1->estado = ENCONTRADA;
        c2->estado = ENCONTRADA;
        jogo->info.pontos += PTS_ACERTO;
        jogo->info.pares++;
        setMensagem(app, "Par encontrado! +10", COR_OK, 1.2);
    } else {
        c1->estado = OCULTA;
        c2->estado = OCULTA;
        jogo->info.pontos -= PTS_ERRO;
        setMensagem(app, "Não é um par... -2", COR_ERRO, 1.2);
    }
    jogo->primeira = -1;
    jogo->segunda = -1;
    jogo->aguardando = 0;

    if (jogo->info.pares == jogo->info.total / 2) {
        app->tela = TELA_FIM;
        app->confirmando = 0;
        app->msgAte = 0;
    }
}

/* Se há um par esperando para ser resolvido, resolve agora
 * (usado antes de salvar ou de abrir a confirmação). */
static void finalizarPendencia(App *app) {
    if (app->jogo.aguardando)
        resolverPar(app);
}

/* Trata o clique em uma carta */
static void selecionarCarta(App *app, int idx) {
    Jogo *jogo = &app->jogo;
    if (idx < 0 || jogo->aguardando)
        return;

    Carta *c = cartaIdx(jogo, idx);
    if (c->estado != OCULTA)        /* só cartas viradas para baixo */
        return;

    c->estado = VIRADA;

    if (jogo->primeira < 0) {       /* primeira carta do turno */
        jogo->primeira = idx;
        return;
    }

    /* Mostra a segunda carta antes de atualizar a pontuação e o aviso. */
    jogo->segunda = idx;
    jogo->aguardando = 1;
    if (cartaIdx(jogo, jogo->primeira)->valor == c->valor) {
        jogo->tempoResolver = al_get_time() + TEMPO_ACERTO;
    } else {
        jogo->tempoResolver = al_get_time() + TEMPO_ERRO;
    }
}

/* Atualização feita a cada tick do timer (60x por segundo) */
static void atualizar(App *app) {
    if (app->tela != TELA_JOGO)
        return;

    Jogo *jogo = &app->jogo;

    /* anima o giro das cartas em direção ao alvo (1 = virada, 0 = de costas) */
    float passo = 7.0f / (float) FPS;
    for (int idx = 0; idx < jogo->info.total; idx++) {
        float alvo = (cartaIdx(jogo, idx)->estado == VIRADA) ? 1.0f : 0.0f;
        if (jogo->anim[idx] < alvo) {
            jogo->anim[idx] += passo;
            if (jogo->anim[idx] > alvo) jogo->anim[idx] = alvo;
        } else if (jogo->anim[idx] > alvo) {
            jogo->anim[idx] -= passo;
            if (jogo->anim[idx] < alvo) jogo->anim[idx] = alvo;
        }
    }

    if (jogo->aguardando && al_get_time() >= jogo->tempoResolver)
        resolverPar(app);
}

/* ------------------------- AÇÕES (menu, salvar, sair...) ------------------------- */

static void executarDestino(App *app) {
    if (app->destino == DEST_SAIR)
        app->rodando = 0;
    else
        irParaMenu(app);
}

/* Abre a caixa "Salvar antes de sair?" */
static void abrirConfirmacao(App *app, Destino dest) {
    finalizarPendencia(app);

    if (app->tela != TELA_JOGO) {
        /* a última jogada terminou a partida: não há o que salvar */
        if (dest == DEST_SAIR)
            app->rodando = 0;
        return;
    }
    app->confirmando = 1;
    app->destino = dest;
}

/* Pedido de saída do programa (botão Sair ou fechar a janela) */
static void pedirSaida(App *app) {
    if (app->tela != TELA_JOGO)
        app->rodando = 0;
    else if (app->confirmando)
        app->destino = DEST_SAIR;   /* já está perguntando: passa a sair do programa */
    else
        abrirConfirmacao(app, DEST_SAIR);
}

static void iniciarPartida(App *app, int total) {
    if (criarNovoJogo(&app->jogo, total)) {
        app->ultimoTotal = total;
        app->tela = TELA_JOGO;
        app->msgAte = 0;
    } else {
        setMensagem(app, "Erro: memória insuficiente.", COR_ERRO, 3);
    }
}

static void executarAcao(App *app, int id) {
    switch (id) {
        case ACAO_NOVO:
            app->tela = TELA_QUANTIDADE;
            break;

        case ACAO_CARREGAR:
            if (carregarJogo(&app->jogo)) {
                app->ultimoTotal = app->jogo.info.total;
                app->tela = TELA_JOGO;
                app->msgAte = 0;
            } else {
                app->temSave = existeSave();
                setMensagem(app, "Não foi possível carregar o jogo salvo.", COR_ERRO, 3);
            }
            break;

        case ACAO_Q18: iniciarPartida(app, 18); break;
        case ACAO_Q20: iniciarPartida(app, 20); break;
        case ACAO_Q22: iniciarPartida(app, 22); break;

        case ACAO_VOLTAR:
            app->tela = TELA_MENU;
            break;

        case ACAO_SALVAR:
            finalizarPendencia(app);
            if (app->tela != TELA_JOGO)
                break;                       /* a partida acabou agora */
            if (salvarJogo(&app->jogo)) {
                app->temSave = 1;
                setMensagem(app, "Jogo salvo!", COR_OK, 2);
            } else {
                setMensagem(app, "Erro ao salvar o jogo.", COR_ERRO, 3);
            }
            break;

        case ACAO_MENU:
            abrirConfirmacao(app, DEST_MENU);
            break;

        case ACAO_SAIR:
            pedirSaida(app);
            break;

        case ACAO_CONF_SALVAR:
            if (salvarJogo(&app->jogo)) {
                app->temSave = 1;
                setMensagem(app, "Jogo salvo!", COR_OK, 2);
                executarDestino(app);
            } else {
                setMensagem(app, "Erro ao salvar o jogo.", COR_ERRO, 3);
            }
            break;

        case ACAO_CONF_NAO:
            executarDestino(app);
            break;

        case ACAO_CONF_CANCELAR:
            app->confirmando = 0;
            break;

        case ACAO_JOGAR_DE_NOVO:
            liberarJogo(&app->jogo);
            iniciarPartida(app, app->ultimoTotal);
            if (app->tela != TELA_JOGO)     /* se falhou, volta ao menu */
                irParaMenu(app);
            break;

        case ACAO_FIM_MENU:
            irParaMenu(app);
            break;
    }
}

/* ------------------------- ENTRADA ------------------------- */

static void tratarClique(App *app, float x, float y) {
    Botao botoes[MAX_BOTOES];
    int n = montarBotoes(app, botoes);

    for (int i = 0; i < n; i++) {
        if (dentro(x, y, botoes[i].x, botoes[i].y, botoes[i].w, botoes[i].h)) {
            executarAcao(app, botoes[i].id);
            return;
        }
    }

    /* Não clicou em botão: pode ter clicado numa carta */
    if (app->tela == TELA_JOGO && !app->confirmando) {
        Layout lay;
        calcularLayout(&app->jogo.info, &lay);
        selecionarCarta(app, cartaSobPonto(&lay, &app->jogo.info, x, y));
    }
}

static void tratarEsc(App *app) {
    switch (app->tela) {
        case TELA_MENU:       app->rodando = 0;               break;
        case TELA_QUANTIDADE: app->tela = TELA_MENU;          break;
        case TELA_FIM:        irParaMenu(app);                break;
        case TELA_JOGO:
            if (app->confirmando)
                app->confirmando = 0;
            else
                abrirConfirmacao(app, DEST_MENU);
            break;
    }
}

/* ------------------------- MAIN ------------------------- */

int main(int argc, char **argv) {
    (void) argc;
    (void) argv;

    /* ----- inicialização do Allegro ----- */
    if (!al_init() || !al_init_primitives_addon() || !al_init_font_addon() ||
        !al_init_image_addon()) {
        fprintf(stderr, "Erro: falha ao inicializar o Allegro.\n");
        return 1;
    }
    if (!al_install_mouse() || !al_install_keyboard()) {
        fprintf(stderr, "Erro: falha ao instalar mouse/teclado.\n");
        return 1;
    }

    /* pede suavização (antialiasing) se a placa de vídeo suportar */
    al_set_new_display_option(ALLEGRO_SAMPLE_BUFFERS, 1, ALLEGRO_SUGGEST);
    al_set_new_display_option(ALLEGRO_SAMPLES, 4, ALLEGRO_SUGGEST);

    ALLEGRO_DISPLAY *display = al_create_display(JANELA_W, JANELA_H);
    ALLEGRO_TIMER *timer = al_create_timer(1.0 / FPS);
    ALLEGRO_EVENT_QUEUE *fila = al_create_event_queue();
    g_fonte = al_create_builtin_font();

    if (!display || !timer || !fila || !g_fonte) {
        fprintf(stderr, "Erro: falha ao criar janela, timer, fila ou fonte.\n");
        if (g_fonte) al_destroy_font(g_fonte);
        if (fila) al_destroy_event_queue(fila);
        if (timer) al_destroy_timer(timer);
        if (display) al_destroy_display(display);
        return 1;
    }
    al_set_window_title(display, "Jogo da Memória - Amigos");
    /* Filtragem suave ao reduzir as fotos para o tamanho das cartas. */
    al_set_new_bitmap_flags(al_get_new_bitmap_flags() | ALLEGRO_MIN_LINEAR | ALLEGRO_MAG_LINEAR);
    carregarFotos();

    al_register_event_source(fila, al_get_display_event_source(display));
    al_register_event_source(fila, al_get_keyboard_event_source());
    al_register_event_source(fila, al_get_mouse_event_source());
    al_register_event_source(fila, al_get_timer_event_source(timer));

    /* ----- estado inicial ----- */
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

    /* ----- laço principal ----- */
    while (app.rodando) {
        ALLEGRO_EVENT ev;
        al_wait_for_event(fila, &ev);

        switch (ev.type) {
            case ALLEGRO_EVENT_DISPLAY_CLOSE:
                pedirSaida(&app);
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
                if (ev.mouse.button == 1) {          /* botão esquerdo */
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

        /* só desenha quando não há mais eventos esperando */
        if (precisaDesenhar && al_is_event_queue_empty(fila)) {
            desenhar(&app);
            al_flip_display();
            precisaDesenhar = 0;
        }
    }

    /* ----- limpeza ----- */
    liberarJogo(&app.jogo);
    liberarFotos();
    al_shutdown_image_addon();
    al_destroy_font(g_fonte);
    al_destroy_event_queue(fila);
    al_destroy_timer(timer);
    al_destroy_display(display);
    return 0;
}
