/* ============================================================================
 * ncurses_ui.c
 *
 * Todas as rotinas de interface em modo texto (ncurses). A tela NUNCA e
 * limpa: cada chamada apenas imprime mais conteudo a partir da posicao
 * atual do cursor, e a janela rola automaticamente (scrollok) quando o
 * conteudo passa do fim da tela -- como um historico continuo de tudo
 * que foi feito, com o menu sempre reaparecendo apos a arvore.
 * ==========================================================================*/

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ncurses.h>
#include "btree.h"

#define BUF_SIZE 512

void ui_init(void) {
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    scrollok(stdscr, TRUE); /* permite rolagem natural, sem jamais limpar a tela */
    curs_set(0);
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
 * por compatibilidade), percorrendo diretamente a estrutura de paginas:
 *
 *   [40]
 *   |-- [20 30]
 *   `-- [50 60 70]
 * -------------------------------------------------------------------*/

static void format_keys(const BTreeNode *node, char *out, size_t outsize) {
    size_t pos = 0;
    out[pos++] = '[';
    out[pos] = '\0';
    for (int i = 0; i < node->n; i++) {
        char num[16];
        int written = snprintf(num, sizeof(num), i == 0 ? "%d" : " %d", node->keys[i]);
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

    if (!node->leaf) {
        char new_prefix[BUF_SIZE];
        if (is_root) {
            new_prefix[0] = '\0';
        } else {
            snprintf(new_prefix, sizeof(new_prefix), "%s%s", prefix, is_last ? "    " : "|   ");
        }
        for (int i = 0; i <= node->n; i++) {
            print_page_lines(node->children[i], new_prefix, i == node->n, 0);
        }
    }
}
#pragma GCC diagnostic pop

void ui_print_tree(const BTree *t) {
    printw("--------------------------------------------------\n");
    printw("Arvore B (ordem d=%d):\n", t->d);
    if (btree_is_empty(t)) {
        printw("(arvore vazia)\n");
    } else {
        print_page_lines(t->root, "", 1, 1);
    }
    printw("--------------------------------------------------\n");
    refresh();
}
