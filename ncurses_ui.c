/* ============================================================================
 * ncurses_ui.c
 *
 * Todas as rotinas de interface em modo texto (ncurses). A tela NUNCA e
 * limpa: cada chamada apenas imprime mais conteudo a partir da posicao
 * atual do cursor, e a janela rola automaticamente (scrollok) quando o
 * conteudo passa do fim da tela -- como um historico continuo de tudo
 * que foi feito, com o menu sempre reaparecendo apos a arvore.
 *
 * Este arquivo NAO enxerga a estrutura interna de BTree/BTreeNode (nao
 * ha nenhum arquivo .h no programa). Para ele, os dois sao tipos
 * OPACOS: so podem ser manipulados por ponteiro, atraves das funcoes de
 * acesso declaradas logo abaixo (definidas de fato em main.c).
 * ==========================================================================*/

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ncurses.h>

/* --------------------------------------------------------------------------
 * Tipos opacos e PROTOTIPOS DE main.c
 * (definidos naquele arquivo; repetidos aqui pois o programa nao usa
 * nenhum arquivo .h -- devem ficar identicos aos das definicoes reais)
 * ------------------------------------------------------------------------*/

typedef struct BTree BTree;
typedef struct BTreeNode BTreeNode;

int               btree_is_empty(const BTree *t);
int               btree_get_d(const BTree *t);
const BTreeNode  *btree_get_root(const BTree *t);
int               node_is_leaf(const BTreeNode *node);
int               node_num_keys(const BTreeNode *node);
int               node_key_at(const BTreeNode *node, int i);
const BTreeNode  *node_child_at(const BTreeNode *node, int i);

#define BUF_SIZE 512

/* --------------------------------------------------------------------------
 * Inicializacao / encerramento / leitura de teclado
 * ------------------------------------------------------------------------*/

void ui_init(void) {
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    scrollok(stdscr, TRUE); /* permite rolagem natural, sem jamais limpar a tela */
    curs_set(0);

    /* Descarta qualquer tecla que tenha ficado pendente no buffer do
     * terminal (ex.: Enters extras digitados por habito logo apos
     * informar a ordem d, antes do ncurses assumir o controle da
     * entrada). Sem isso, esses caracteres residuais seriam lidos como
     * escolhas invalidas assim que o menu aparecesse pela primeira vez. */
    flushinp();
}

void ui_shutdown(void) {
    endwin();
}

void ui_print_status(const char *msg) {
    printw("\n>> %s\n", msg);
    refresh();
}

void ui_print_menu(void) {
    printw("\n--- Menu ---\n");
    printw("  1. Buscar chave\n");
    printw("  2. Inserir chave\n");
    printw("  3. Remover chave\n");
    printw("  4. Sair\n");
    printw("Escolha uma opcao: ");
    refresh();
}

int ui_read_choice(void) {
    int ch = getch();
    if (ch == ERR) {
        /* Nenhuma tecla pode ser lida: normalmente sinal de que o
         * programa nao esta rodando em um terminal interativo de
         * verdade (entrada padrao redirecionada/fechada). Encerra com
         * uma mensagem clara em vez de ficar em loop imprimindo
         * "opcao invalida" sem parar. */
        endwin();
        fprintf(stderr,
                "\nErro: nao foi possivel ler uma tecla do teclado.\n"
                "Verifique se o programa esta sendo executado em um terminal\n"
                "interativo real (e nao com a entrada redirecionada).\n");
        exit(EXIT_FAILURE);
    }
    if (ch >= 32 && ch < 127) printw("%c\n", ch); /* eco manual (noecho esta ativo) */
    else printw("\n");
    refresh();
    return ch;
}

int ui_ask_int(const char *prompt, int *out) {
    char text[64];

    printw("%s", prompt);
    refresh();

    echo();
    curs_set(1);
    getnstr(text, (int) sizeof(text) - 1);
    noecho();
    curs_set(0);
    refresh();

    char *endptr;
    long val = strtol(text, &endptr, 10);
    while (*endptr == ' ' || *endptr == '\t') endptr++;
    if (endptr == text || *endptr != '\0') return 0;

    *out = (int) val;
    return 1;
}

/* ---------------------------------------------------------------------
 * Impressao grafica da arvore, no estilo do comando "tree" (ASCII puro,
 * por compatibilidade), percorrendo a arvore apenas pelas funcoes de
 * acesso (node_is_leaf, node_num_keys, node_key_at, node_child_at):
 *
 *   [40]
 *   |-- [20 30]
 *   `-- [50 60 70]
 * -------------------------------------------------------------------*/

static void format_keys(const BTreeNode *node, char *out, size_t outsize) {
    size_t pos = 0;
    out[pos++] = '[';
    out[pos] = '\0';
    int m = node_num_keys(node);
    for (int i = 0; i < m; i++) {
        char num[16];
        int written = snprintf(num, sizeof(num), i == 0 ? "%d" : " %d", node_key_at(node, i));
        if (pos + (size_t) written + 2 >= outsize) break;
        memcpy(out + pos, num, (size_t) written);
        pos += (size_t) written;
        out[pos] = '\0';
    }
    out[pos++] = ']';
    out[pos] = '\0';
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
static void print_page_lines(const BTreeNode *node, const char *prefix, int is_last, int is_root) {
    char keystr[BUF_SIZE];
    format_keys(node, keystr, sizeof(keystr));

    if (is_root) {
        printw("%s\n", keystr);
    } else {
        printw("%s%s%s\n", prefix, is_last ? "`-- " : "|-- ", keystr);
    }

    if (!node_is_leaf(node)) {
        char new_prefix[BUF_SIZE];
        if (is_root) {
            new_prefix[0] = '\0';
        } else {
            snprintf(new_prefix, sizeof(new_prefix), "%s%s", prefix, is_last ? "    " : "|   ");
        }
        int m = node_num_keys(node);
        for (int i = 0; i <= m; i++) {
            print_page_lines(node_child_at(node, i), new_prefix, i == m, 0);
        }
    }
}
#pragma GCC diagnostic pop

void ui_print_tree(const BTree *t) {
    printw("--------------------------------------------------\n");
    printw("Arvore B (ordem d=%d):\n", btree_get_d(t));
    if (btree_is_empty(t)) {
        printw("(arvore vazia)\n");
    } else {
        print_page_lines(btree_get_root(t), "", 1, 1);
    }
    printw("--------------------------------------------------\n");
    refresh();
}
