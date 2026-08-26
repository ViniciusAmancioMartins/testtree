/* ============================================================================
 * btree.h
 *
 * Arvore B de ordem d (d natural), para chaves inteiras, seguindo a
 * definicao classica de pagina/entrada (Szwarcfiter & Markenzon):
 *
 *   - A raiz e uma folha ou tem pelo menos dois filhos.
 *   - Cada pagina, exceto raiz e folhas, possui no minimo d+1 filhos.
 *   - Cada pagina tem no maximo 2d+1 filhos.
 *   - Todas as folhas estao no mesmo nivel.
 *   - Uma pagina com m chaves possui m+1 filhos: p0,p1,...,pm.
 *   - A raiz possui entre 1 e 2d chaves (ou a arvore inteira esta vazia).
 *   - As demais paginas possuem entre d e 2d chaves.
 *   - As chaves s1,s2,...,sm de uma pagina estao ordenadas dentro dela.
 *
 * Cada pagina e alocada com uma posicao extra de chave e de filho (folga
 * transitoria de 1), usada apenas durante os algoritmos de insercao
 * (cisao) e remocao (concatenacao/redistribuicao); esse estouro nunca
 * fica visivel fora dessas rotinas.
 * ==========================================================================*/

#ifndef BTREE_H
#define BTREE_H

typedef struct BTreeNode {
    int n;                       /* numero de chaves (m) atualmente na pagina */
    int *keys;                   /* s1..sm  (indices 0..n-1), tamanho 2d+1    */
    struct BTreeNode **children; /* p0..pm  (indices 0..n),   tamanho 2d+2    */
    int leaf;                    /* 1 se a pagina e uma folha, 0 caso contrario */
} BTreeNode;

typedef struct {
    BTreeNode *root; /* raiz da arvore; NULL enquanto a arvore esta vazia */
    int d;           /* ordem d da arvore, definida na criacao            */
} BTree;

/* Informacoes sobre o que mudou em uma operacao, usadas pela interface
 * para narrar o resultado ao usuario. */
typedef struct {
    int splits;          /* insercao: quantas cisoes de pagina ocorreram      */
    int was_internal;    /* remocao: 1 se a chave estava numa pagina interna  */
    int successor_key;   /* remocao: chave sucessora usada na substituicao    */
    int concatenations;  /* remocao: quantas concatenacoes de pagina ocorreram*/
    int redistributions; /* remocao: quantas redistribuicoes ocorreram        */
} BTreeOpInfo;

/* ---------------------- algoritmos da arvore B (main.c) ------------------ */

BTree *btree_create(int d);
void   btree_destroy(BTree *t);
int    btree_is_empty(const BTree *t);

/* Algoritmo BuscaB: retorna 1 se x foi encontrada, 0 caso contrario. */
int btree_search(const BTree *t, int key);

/* Insere x. Retorna 1 se x foi de fato incluida, 0 se ja existia. */
int btree_insert(BTree *t, int key, BTreeOpInfo *info);

/* Remove x. Retorna 1 se x foi encontrada e removida, 0 caso contrario. */
int btree_delete(BTree *t, int key, BTreeOpInfo *info);

/* ---------------------- interface ncurses (ncurses_ui.c) ----------------- */

void ui_init(void);
void ui_shutdown(void);

/* Imprime uma linha de status descrevendo o que mudou na ultima operacao
 * (ou o estado inicial, antes de qualquer operacao). */
void ui_print_status(const char *msg);

/* Imprime a arvore inteira (sempre, mesmo vazia), no estilo grafico
 * usado pelo comando "tree". */
void ui_print_tree(const BTree *t);

/* Imprime o menu de opcoes. */
void ui_print_menu(void);

/* Le uma unica tecla de escolha do menu (bloqueante). */
int ui_read_choice(void);

/* Pede um numero inteiro ao usuario (com eco). Retorna 1 e grava em *out
 * se a leitura foi valida; retorna 0 caso o usuario tenha digitado algo
 * que nao e um inteiro (a interface deve pedir novamente). */
int ui_ask_int(const char *prompt, int *out);

#endif /* BTREE_H */
