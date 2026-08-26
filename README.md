# Árvore B de ordem d — interface texto (ncurses)

Programa em C para Linux: árvore B de ordem d para chaves inteiras, com
busca, inserção (cisão de página), remoção (concatenação/redistribuição
de página) e desalocação completa. A cada operação, a árvore é impressa
automaticamente na tela via **ncurses**.

## Arquivos — apenas 2 arquivos-fonte, sem nenhum `.h`

| Arquivo         | Conteúdo                                                                 |
|-----------------|---------------------------------------------------------------------------|
| `main.c`        | Struct da árvore/página, algoritmos (BuscaB, inserção, remoção, desalocação), funções de acesso e `main()` com o laço do menu |
| `ncurses_ui.c`  | Toda a interface ncurses: impressão da árvore, status, menu e leitura de entrada |
| `Makefile`      | Apenas por conveniência (não é a única forma de compilar — veja abaixo)  |

Como não há arquivo `.h`, cada um dos dois arquivos declara localmente
os protótipos das funções que usa do outro (bloco comentado
"PROTOTIPOS DE ..." no topo de cada um). Para `ncurses_ui.c`, a árvore
é um **tipo opaco**: ele nunca acessa os campos internos de
`BTree`/`BTreeNode` diretamente, apenas através de funções de acesso
definidas em `main.c` (`btree_get_d`, `btree_get_root`, `node_is_leaf`,
`node_num_keys`, `node_key_at`, `node_child_at`).

## Compilando

**Opção 1 — Makefile:**
```bash
make
```

**Opção 2 — comando manual (sem Makefile):**
```bash
gcc -Wall -Wextra -std=c11 -O2 -o btree main.c ncurses_ui.c -lncurses
```

Se faltar o header do ncurses, instale com:
```bash
sudo apt-get install libncurses-dev
```

## Executando

```bash
./btree
```

1. Primeiro é pedida a ordem **d** (inteiro ≥ 1), digitada normalmente
   no terminal (antes de entrar em modo ncurses).
2. A partir daí a tela ncurses assume, e **a cada iteração** ela:
   1. mostra uma linha de status contando o que mudou na última
      operação (ex.: `Insercao: chave 45 incluida; foi necessario
      cindir 1 pagina(s)...` ou `Remocao: chave 10 removida (estava em
      pagina interna; substituida pela sucessora 12)...`);
   2. imprime a árvore inteira, sempre — mesmo vazia;
   3. mostra o menu (`1. Buscar`, `2. Inserir`, `3. Remover`, `4. Sair`).
3. **A tela nunca é limpa.** A saída vai rolando naturalmente, como um
   histórico contínuo de tudo que foi feito na sessão.
4. Escolha **4** para sair — a árvore inteira é desalocada antes do
   programa encerrar.

## Convenção de árvore B adotada

- A raiz é uma folha ou tem pelo menos dois filhos;
- cada página, exceto raiz e folhas, tem no mínimo **d+1** filhos;
- cada página tem no máximo **2d+1** filhos (ou seja, no máximo 2d
  chaves e no mínimo d chaves, exceto a raiz);
- a raiz tem entre 1 e 2d chaves (ou a árvore está vazia);
- todas as folhas ficam no mesmo nível;
- uma página com m chaves tem m+1 filhos p0,...,pm.

**Inserção**: desce-se até a folha correta (BuscaB) e inclui-se a
chave. Se a página passa a ter 2d+1 chaves, ela é **cindida**: fica com
d chaves; uma nova página recebe as demais; a chave mediana sobe para
a página pai — cisão que pode se propagar até a raiz.

**Remoção**: se a chave está numa folha, remove-se diretamente. Se está
numa página interna, ela é substituída pela chave **imediatamente
maior** (sucessora, que está necessariamente numa folha), removida
recursivamente dessa folha. Se, após a remoção, uma página fica com
menos de d chaves, corrige-se com **redistribuição** (empréstimo de uma
página irmã adjacente com folga) ou, quando isso não é possível, com
**concatenação** (fusão com uma página irmã, descendo a chave
separadora do pai) — concatenação que pode se propagar até a raiz;
redistribuição nunca se propaga.
