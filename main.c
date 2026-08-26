/* ============================================================================
 * main.c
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
 *
 * Este arquivo contem a estrutura de dados, os algoritmos (BuscaB,
 * insercao com cisao, remocao com concatenacao/redistribuicao,
 * desalocacao) e a funcao main() com o laco do menu. As funcoes de
 * interface (impressao, leitura de teclado) estao em ncurses_ui.c; como
 * o programa e composto por apenas estes dois arquivos .c (sem nenhum
 * .h), cada um declara localmente os protótipos do que precisa do
 * outro -- ver a secao "PROTOTIPOS DE ncurses_ui.c" mais abaixo. Para o
 * lado de la, a arvore e um tipo OPACO: ncurses_ui.c nunca acessa
 * node->keys, node->children etc. diretamente, apenas atraves das
 * funcoes de acesso definidas aqui (node_is_leaf, node_num_keys, ...).
 * ==========================================================================*/

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------
 * Estrutura da arvore B
 * ------------------------------------------------------------------------*/

typedef struct BTreeNode {
    int n;                       /* numero de chaves (m) atualmente na pagina */
    int *keys;                   /* s1..sm  (indices 0..n-1), tamanho 2d+1    */
    struct BTreeNode **children; /* p0..pm  (indices 0..n),   tamanho 2d+2    */
    int leaf;                    /* 1 se a pagina e uma folha, 0 caso contrario */
} BTreeNode;

typedef struct BTree {
    BTreeNode *root; /* raiz da arvore; NULL enquanto a arvore esta vazia */
    int d;           /* ordem d da arvore, definida na criacao            */
} BTree;

/* Informacoes sobre o que mudou em uma operacao de insercao/remocao,
 * usadas apenas dentro deste arquivo para montar a mensagem de status
 * exibida ao usuario. */
typedef struct {
    int splits;          /* insercao: quantas cisoes de pagina ocorreram      */
    int was_internal;    /* remocao: 1 se a chave estava numa pagina interna  */
    int successor_key;   /* remocao: chave sucessora usada na substituicao    */
    int concatenations;  /* remocao: quantas concatenacoes de pagina ocorreram*/
    int redistributions; /* remocao: quantas redistribuicoes ocorreram        */
} BTreeOpInfo;

/* --------------------------------------------------------------------------
 * PROTOTIPOS DE ncurses_ui.c
 * (definidos naquele arquivo; repetidos aqui pois o programa nao usa
 * nenhum arquivo .h -- devem ficar identicos aos das definicoes reais)
 * ------------------------------------------------------------------------*/

void ui_init(void);
void ui_shutdown(void);
void ui_print_status(const char *msg);
void ui_print_tree(const BTree *t);
void ui_print_menu(void);
int  ui_read_choice(void);
int  ui_ask_int(const char *prompt, int *out);

/* --------------------------------------------------------------------------
 * Criacao / desalocacao de paginas
 * ------------------------------------------------------------------------*/

static BTreeNode *node_create(int d, int leaf) {
    BTreeNode *node = (BTreeNode *) malloc(sizeof(BTreeNode));
    if (!node) { fprintf(stderr, "Erro: memoria insuficiente.\n"); exit(EXIT_FAILURE); }
    node->n = 0;
    node->leaf = leaf;
    /* +1 chave e +1 filho de folga (usados apenas durante cisao/concatenacao) */
    node->keys = (int *) malloc(sizeof(int) * (size_t) (2 * d + 1));
    node->children = (BTreeNode **) malloc(sizeof(BTreeNode *) * (size_t) (2 * d + 2));
    if (!node->keys || !node->children) { fprintf(stderr, "Erro: memoria insuficiente.\n"); exit(EXIT_FAILURE); }
    return node;
}

static void node_free_shallow(BTreeNode *node) {
    free(node->keys);
    free(node->children);
    free(node);
}

static void node_destroy(BTreeNode *node) {
    if (!node) return;
    if (!node->leaf) {
        for (int i = 0; i <= node->n; i++) node_destroy(node->children[i]);
    }
    node_free_shallow(node);
}

BTree *btree_create(int d) {
    BTree *t = (BTree *) malloc(sizeof(BTree));
    if (!t) { fprintf(stderr, "Erro: memoria insuficiente.\n"); exit(EXIT_FAILURE); }
    t->d = d;
    t->root = NULL;
    return t;
}

void btree_destroy(BTree *t) {
    if (!t) return;
    node_destroy(t->root);
    free(t);
}

int btree_is_empty(const BTree *t) { return t->root == NULL; }

/* --------------------------------------------------------------------------
 * Funcoes de acesso (para ncurses_ui.c imprimir a arvore sem enxergar
 * os campos internos de BTreeNode/BTree diretamente).
 * ------------------------------------------------------------------------*/

int btree_get_d(const BTree *t) { return t->d; }
const BTreeNode *btree_get_root(const BTree *t) { return t->root; }
int node_is_leaf(const BTreeNode *node) { return node->leaf; }
int node_num_keys(const BTreeNode *node) { return node->n; }
int node_key_at(const BTreeNode *node, int i) { return node->keys[i]; }
const BTreeNode *node_child_at(const BTreeNode *node, int i) { return node->children[i]; }

/* --------------------------------------------------------------------------
 * Algoritmo BuscaB
 *
 * Em cada pagina, procura-se a primeira posicao i tal que x <= s[i]; se
 * s[i] == x, a chave foi encontrada nesta pagina (f=1). Caso contrario,
 * a busca prossegue pelo filho pont[i]; se a pagina atual e uma folha e
 * a chave nao foi achada, a busca termina sem sucesso (f=0).
 * ------------------------------------------------------------------------*/

static int find_index(const BTreeNode *node, int key) {
    int i = 0;
    while (i < node->n && key > node->keys[i]) i++;
    return i;
}

static int node_search(const BTreeNode *node, int key) {
    if (!node) return 0;
    int i = find_index(node, key);
    if (i < node->n && node->keys[i] == key) return 1;
    if (node->leaf) return 0;
    return node_search(node->children[i], key);
}

int btree_search(const BTree *t, int key) {
    return node_search(t->root, key);
}

/* --------------------------------------------------------------------------
 * Insercao (com cisao de pagina)
 *
 * Desce-se ate a folha correta (BuscaB) e inclui-se a chave na g-esima
 * posicao. Ao retornar da recursao, se a pagina ficou com 2d+1 chaves
 * (estourou), ela e cindida em duas paginas de d chaves: P fica com
 * p0,(s1,p1),...,(sd,pd); a nova pagina Q recebe pd+1,(sd+2,pd+2),...,
 * (s2d+1,p2d+1); a entrada (sd+1, ptQ) e incluida na pagina pai W, que
 * por sua vez pode precisar ser cindida -- a cisao se propaga ate a
 * raiz, se necessario. Se a propria raiz for cindida, uma nova raiz e
 * criada com 1 chave e 2 filhos.
 * ------------------------------------------------------------------------*/

static void leaf_insert_at(BTreeNode *node, int i, int key) {
    for (int j = node->n; j > i; j--) node->keys[j] = node->keys[j - 1];
    node->keys[i] = key;
    node->n++;
}

static void internal_insert_at(BTreeNode *node, int i, int key, BTreeNode *right_child) {
    for (int j = node->n; j > i; j--) node->keys[j] = node->keys[j - 1];
    for (int j = node->n + 1; j > i + 1; j--) node->children[j] = node->children[j - 1];
    node->keys[i] = key;
    node->children[i + 1] = right_child;
    node->n++;
}

/* Cisao de uma pagina com 2d+1 chaves. A chave mediana (sd+1, indice d)
 * e devolvida em *promoted; a nova pagina Q (a direita) em *new_right. */
static void split_page(int d, BTreeNode *node, int *promoted, BTreeNode **new_right) {
    BTreeNode *right = node_create(d, node->leaf);

    *promoted = node->keys[d];

    for (int j = 0; j < d; j++) right->keys[j] = node->keys[d + 1 + j];
    right->n = d;

    if (!node->leaf) {
        for (int j = 0; j <= d; j++) right->children[j] = node->children[d + 1 + j];
    }

    node->n = d; /* P mantem apenas p0,(s1,p1),...,(sd,pd) */
    *new_right = right;
}

static int insert_rec(int d, BTreeNode *node, int key, int *split, int *promoted,
                       BTreeNode **new_right, int *split_count) {
    *split = 0;
    int i = find_index(node, key);

    if (i < node->n && node->keys[i] == key) {
        return 0; /* chave duplicada: nao ha entradas repetidas */
    }

    int inserted;
    if (node->leaf) {
        leaf_insert_at(node, i, key);
        inserted = 1;
    } else {
        int child_split, child_promoted;
        BTreeNode *child_new_right;
        inserted = insert_rec(d, node->children[i], key, &child_split, &child_promoted,
                               &child_new_right, split_count);
        if (inserted && child_split) {
            internal_insert_at(node, i, child_promoted, child_new_right);
        }
    }

    if (inserted && node->n > 2 * d) {
        split_page(d, node, promoted, new_right);
        *split = 1;
        (*split_count)++;
    }
    return inserted;
}

int btree_insert(BTree *t, int key, BTreeOpInfo *info) {
    if (info) memset(info, 0, sizeof(*info));

    if (!t->root) {
        t->root = node_create(t->d, 1);
        t->root->keys[0] = key;
        t->root->n = 1;
        return 1;
    }

    int split, promoted, split_count = 0;
    BTreeNode *new_right;
    int inserted = insert_rec(t->d, t->root, key, &split, &promoted, &new_right, &split_count);

    if (inserted && split) {
        BTreeNode *new_root = node_create(t->d, 0);
        new_root->keys[0] = promoted;
        new_root->children[0] = t->root;
        new_root->children[1] = new_right;
        new_root->n = 1;
        t->root = new_root;
    }
    if (info) info->splits = split_count;
    return inserted;
}

/* --------------------------------------------------------------------------
 * Remocao (com concatenacao / redistribuicao de paginas)
 *
 * Caso 1: x esta em uma folha -> remove-se a entrada diretamente.
 * Caso 2: x esta em pagina interna -> x e substituida pela chave y
 *         imediatamente maior que x (o sucessor, que necessariamente
 *         esta numa folha F); a partir dai, remove-se y de F.
 * Em ambos os casos a remocao ocorre, de fato, em uma folha. Se essa
 * folha (ou uma pagina ancestral, apos a remocao) ficar com menos de d
 * chaves, corrige-se com uma REDISTRIBUICAO (emprestimo de uma chave de
 * uma pagina irma adjacente que tenha mais de d chaves) ou, quando isso
 * nao e possivel, com uma CONCATENACAO (fusao com uma pagina irma
 * adjacente, "descendo" a chave separadora da pagina pai). Uma
 * concatenacao pode se propagar ate a raiz; uma redistribuicao nunca se
 * propaga, pois a pagina pai mantem o mesmo numero de chaves.
 * ------------------------------------------------------------------------*/

static void remove_from_leaf_at(BTreeNode *node, int i) {
    for (int j = i; j < node->n - 1; j++) node->keys[j] = node->keys[j + 1];
    node->n--;
}

/* Menor chave da subarvore enraizada em 'node' -- por construcao, esta
 * sempre em uma folha (desce-se sempre pelo filho mais a esquerda). */
static int get_min_key(BTreeNode *node) {
    while (!node->leaf) node = node->children[0];
    return node->keys[0];
}

/* Concatenacao: funde node->children[idx], a chave node->keys[idx] e
 * node->children[idx+1] em uma unica pagina (a da esquerda). A pagina
 * da direita e liberada; 'node' perde uma chave e um filho. */
static void concat_pages(BTreeNode *node, int idx) {
    BTreeNode *left = node->children[idx];
    BTreeNode *right = node->children[idx + 1];

    left->keys[left->n] = node->keys[idx];
    for (int j = 0; j < right->n; j++) left->keys[left->n + 1 + j] = right->keys[j];
    if (!left->leaf) {
        for (int j = 0; j <= right->n; j++) left->children[left->n + 1 + j] = right->children[j];
    }
    left->n = left->n + 1 + right->n;

    for (int j = idx; j < node->n - 1; j++) node->keys[j] = node->keys[j + 1];
    for (int j = idx + 1; j < node->n; j++) node->children[j] = node->children[j + 1];
    node->n--;

    node_free_shallow(right);
}

/* Redistribuicao a partir da pagina irma esquerda (children[idx-1]). */
static void redistribute_from_left(BTreeNode *node, int idx) {
    BTreeNode *child = node->children[idx];
    BTreeNode *left = node->children[idx - 1];

    for (int j = child->n; j > 0; j--) child->keys[j] = child->keys[j - 1];
    child->keys[0] = node->keys[idx - 1];
    if (!child->leaf) {
        for (int j = child->n + 1; j > 0; j--) child->children[j] = child->children[j - 1];
        child->children[0] = left->children[left->n];
    }
    child->n++;

    node->keys[idx - 1] = left->keys[left->n - 1];
    left->n--;
}

/* Redistribuicao a partir da pagina irma direita (children[idx+1]). */
static void redistribute_from_right(BTreeNode *node, int idx) {
    BTreeNode *child = node->children[idx];
    BTreeNode *right = node->children[idx + 1];

    child->keys[child->n] = node->keys[idx];
    if (!child->leaf) {
        child->children[child->n + 1] = right->children[0];
    }
    child->n++;

    node->keys[idx] = right->keys[0];
    for (int j = 0; j < right->n - 1; j++) right->keys[j] = right->keys[j + 1];
    if (!right->leaf) {
        for (int j = 0; j < right->n; j++) right->children[j] = right->children[j + 1];
    }
    right->n--;
}

/* Garante que node->children[idx] tenha pelo menos d chaves, usando
 * redistribuicao (se algum irmao adjacente tiver folga) ou concatenacao
 * (caso contrario). Incrementa os contadores em 'info' de acordo. */
static void fix_child(int d, BTreeNode *node, int idx, BTreeOpInfo *info) {
    BTreeNode *child = node->children[idx];
    if (child->n >= d) return;

    if (idx > 0 && node->children[idx - 1]->n > d) {
        redistribute_from_left(node, idx);
        if (info) info->redistributions++;
    } else if (idx < node->n && node->children[idx + 1]->n > d) {
        redistribute_from_right(node, idx);
        if (info) info->redistributions++;
    } else if (idx > 0) {
        concat_pages(node, idx - 1);
        if (info) info->concatenations++;
    } else {
        concat_pages(node, idx);
        if (info) info->concatenations++;
    }
}

static int delete_rec(int d, BTreeNode *node, int key, BTreeOpInfo *info) {
    int i = find_index(node, key);

    if (i < node->n && node->keys[i] == key) {
        if (node->leaf) {
            remove_from_leaf_at(node, i);
            return 1;
        }
        /* Caso 2: x esta em pagina interna. Substitui-se por y, a chave
         * imediatamente maior (sucessora), que esta necessariamente em
         * uma folha F (get_min_key desce sempre pelo filho esquerdo).
         * Remove-se y recursivamente de F -- essa remocao sempre desce
         * direto ate a folha, sem nunca reencontrar o caso "pagina
         * interna" no caminho, entao nao ha risco de a pagina ficar
         * presa acima do limite maximo de chaves. */
        BTreeNode *right = node->children[i + 1];
        int succ = get_min_key(right);
        node->keys[i] = succ;
        if (info) { info->was_internal = 1; info->successor_key = succ; }
        delete_rec(d, right, succ, info);
        fix_child(d, node, i + 1, info);
        return 1;
    } else {
        if (node->leaf) return 0; /* x nao esta na arvore */
        int found = delete_rec(d, node->children[i], key, info);
        if (found) fix_child(d, node, i, info);
        return found;
    }
}

int btree_delete(BTree *t, int key, BTreeOpInfo *info) {
    if (info) memset(info, 0, sizeof(*info));
    if (!t->root) return 0;

    int found = delete_rec(t->d, t->root, key, info);

    if (found && t->root->n == 0) {
        BTreeNode *old_root = t->root;
        t->root = old_root->leaf ? NULL : old_root->children[0];
        node_free_shallow(old_root);
    }
    return found;
}

/* --------------------------------------------------------------------------
 * Programa principal: le a ordem d, entra no laco do menu.
 * Cada iteracao: mostra o que mudou -> imprime a arvore -> mostra o
 * menu. A tela nunca e limpa; a saida vai se acumulando/rolando, como
 * um historico das operacoes realizadas.
 * ------------------------------------------------------------------------*/

#define MSG_SIZE 512

static int read_order_d(void) {
    char line[128];
    long value;
    while (1) {
        printf("Informe a ordem d da arvore B (numero inteiro, d >= 1): ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) {
            fprintf(stderr, "\nEntrada encerrada. Encerrando o programa.\n");
            exit(EXIT_FAILURE);
        }
        char *endptr;
        value = strtol(line, &endptr, 10);
        while (*endptr == ' ' || *endptr == '\t' || *endptr == '\n' || *endptr == '\r') endptr++;
        if (endptr != line && *endptr == '\0' && value >= 1) return (int) value;
        printf("Valor invalido. Informe um numero inteiro maior ou igual a 1.\n");
    }
}

static int ask_key(const char *action_label) {
    int key;
    while (1) {
        char prompt[128];
        snprintf(prompt, sizeof(prompt), "%s -- digite a chave (inteiro): ", action_label);
        if (ui_ask_int(prompt, &key)) return key;
        ui_print_status("Valor invalido -- digite apenas um numero inteiro. Tente novamente.");
    }
}

int main(void) {
    int d = read_order_d();
    BTree *t = btree_create(d);

    ui_init();

    char status[MSG_SIZE];
    snprintf(status, sizeof(status),
             "Arvore B de ordem d=%d criada (vazia). Escolha uma operacao no menu.", d);

    int running = 1;
    while (running) {
        ui_print_status(status);
        ui_print_tree(t);
        ui_print_menu();

        int choice = ui_read_choice();
        switch (choice) {
            case '1': { /* Buscar */
                int key = ask_key("Buscar chave");
                int found = btree_search(t, key);
                snprintf(status, sizeof(status),
                         found ? "Busca: chave %d ENCONTRADA na arvore."
                               : "Busca: chave %d NAO encontrada na arvore.",
                         key);
                break;
            }
            case '2': { /* Inserir */
                int key = ask_key("Inserir chave");
                BTreeOpInfo info;
                int inserted = btree_insert(t, key, &info);
                if (!inserted) {
                    snprintf(status, sizeof(status),
                             "Insercao: chave %d ja existe na arvore (nenhuma alteracao).", key);
                } else if (info.splits == 0) {
                    snprintf(status, sizeof(status),
                             "Insercao: chave %d incluida na folha (nenhuma cisao necessaria).", key);
                } else {
                    snprintf(status, sizeof(status),
                             "Insercao: chave %d incluida; foi necessario cindir %d pagina(s), "
                             "propagando conforme necessario.",
                             key, info.splits);
                }
                break;
            }
            case '3': { /* Remover */
                int key = ask_key("Remover chave");
                BTreeOpInfo info;
                int removed = btree_delete(t, key, &info);
                if (!removed) {
                    snprintf(status, sizeof(status),
                             "Remocao: chave %d nao encontrada (nenhuma alteracao).", key);
                } else {
                    char base[256];
                    if (info.was_internal) {
                        snprintf(base, sizeof(base),
                                 "Remocao: chave %d removida (estava em pagina interna; "
                                 "substituida pela sucessora %d, removida da folha)",
                                 key, info.successor_key);
                    } else {
                        snprintf(base, sizeof(base), "Remocao: chave %d removida (estava em folha)", key);
                    }
                    if (info.concatenations == 0 && info.redistributions == 0) {
                        snprintf(status, sizeof(status), "%s -- nenhum reequilibrio necessario.", base);
                    } else {
                        snprintf(status, sizeof(status),
                                 "%s -- reequilibrio: %d concatenacao(oes) e %d redistribuicao(oes).",
                                 base, info.concatenations, info.redistributions);
                    }
                }
                break;
            }
            case '4': /* Sair */
                running = 0;
                break;
            default:
                snprintf(status, sizeof(status), "Opcao invalida. Escolha 1, 2, 3 ou 4.");
                break;
        }
    }

    ui_shutdown();

    btree_destroy(t);
    printf("Arvore desalocada. Programa encerrado.\n");
    return 0;
}
