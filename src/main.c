/*
 * ALMOÇO DOS CIENTISTAS (Solução com Flags Atômicas)
 *
 * - Cada hashi é uma 'atomic_t' (flag): 1=livre, 0=ocupado.
 * - Para pegar um hashi, usamos 'atomic_cas' (Compare-And-Swap).
 * - Se falhar, a thread entra em 'busy-wait' (spin-lock)
 * e tenta de novo.
 *
 * - DESVANTAGEM: Ineficiente. Gasta muito CPU em 'busy-wait'
 * ao invés de bloquear.
 *
 * - PREVENÇÃO DE DEADLOCK: Idêntica à Solução 1. O último
 * cientista (ID 4) é 'canhoto' e pega o hashi da DIREITA
 * primeiro.
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#define NUM_JANTADORES 5
#define TAM_STACK 1024
#define PRIORIDADE_JANTADOR 5
#define MAX_REFEICOES 3

static const char *NOMES_JANTADORES[NUM_JANTADORES] = {
    "Newton", "Einstein", "Curie", "Tesla", "Maxwell"
};

/* Estrutura de dados para cada jantador (simplificada) */
typedef struct {
    int id;
    const char *nome;
    int refeicoes_feitas;
} struct_jantador;

/* Globais */
static struct_jantador g_jantadores[NUM_JANTADORES];
static atomic_t g_jantadores_satisfeitos = ATOMIC_INIT(0);

/*
 * PRIMITIVO DE SINCRONIZAÇÃO:
 * Um array de 'flags' atômicas.
 * 1 = Hashi disponível
 * 0 = Hashi ocupado
 */
static atomic_t g_hashi_disponivel[NUM_JANTADORES];

/* Stacks e TIDs */
K_THREAD_STACK_ARRAY_DEFINE(stacks_jantadores, NUM_JANTADORES, TAM_STACK);
static struct k_thread threads_jantadores[NUM_JANTADORES];

/* Macros de vizinhos */
#define HASHI_ESQUERDA(i) (i)
#define HASHI_DIREITA(i) (((i) + 1) % NUM_JANTADORES)


/**
 * @brief Tenta pegar um hashi atomicamente
 * @param hashi_id O ID do hashi a pegar
 * @return true se conseguiu, false se falhou (já estava 0)
 */
static bool tentar_pegar_hashi(int hashi_id)
{
    /*
     * atomic_cas(ponteiro, valor_esperado, novo_valor)
     * Tenta mudar de 1 (livre) para 0 (ocupado).
     * Retorna 'true' se a troca foi feita (era 1).
     * Retorna 'false' se a troca falhou (não era 1).
     */
    return atomic_cas(&g_hashi_disponivel[hashi_id], 1, 0);
}

/**
 * @brief Libera um hashi atomicamente
 * @param hashi_id O ID do hashi a liberar
 */
static void liberar_hashi(int hashi_id)
{
    /* atomic_set(ponteiro, novo_valor) */
    atomic_set(&g_hashi_disponivel[hashi_id], 1); // Define como 'livre'
}


/**
 * @brief Ação de pegar os hashis (Busy-Wait Atômico)
 *
 * Loop de "busy-wait" até conseguir ambos os hashis.
 * Implementa a prevenção de deadlock (cientista 'canhoto').
 */
static void tentar_comer(int id)
{
    int hashi_esq = HASHI_ESQUERDA(id);
    int hashi_dir = HASHI_DIREITA(id);

    printk(" -> %s quer comer. (Precisa dos hashis %d e %d)\n",
           g_jantadores[id].nome, hashi_esq, hashi_dir);

    bool pegou_ambos = false;

    while (!pegou_ambos) {
        if (id == (NUM_JANTADORES - 1)) {
            /*
             * ESTRATÉGIA ANTI-DEADLOCK (Cientista "Canhoto")
             * Pega o da DIREITA primeiro
             */
            if (tentar_pegar_hashi(hashi_dir)) {
                // Conseguiu o da direita, tenta o da esquerda
                if (tentar_pegar_hashi(hashi_esq)) {
                    pegou_ambos = true; // Sucesso!
                } else {
                    // Falhou em pegar o esquerdo, solta o direito
                    liberar_hashi(hashi_dir);
                }
            }
        } else {
            /*
             * ESTRATÉGIA PADRÃO (Cientista "Destro")
             * Pega o da ESQUERDA primeiro
             */
            if (tentar_pegar_hashi(hashi_esq)) {
                // Conseguiu o da esquerda, tenta o da direita
                if (tentar_pegar_hashi(hashi_dir)) {
                    pegou_ambos = true; // Sucesso!
                } else {
                    // Falhou em pegar o direito, solta o esquerdo
                    liberar_hashi(hashi_esq);
                }
            }
        } // fim if/else (canhoto/destro)

        if (!pegou_ambos) {
            /*
             * BUSY-WAIT: Falhou em pegar ambos.
             * Espera um pouquinho e tenta de novo.
             * IMPORTANTE: k_msleep(1) ou k_yield() é vital
             * para não travar o CPU.
             */
            k_msleep(1);
        }
    } // fim while

    printk(" [%s] CONSEGUIU! Pegou ambos os hashis. \n",
           g_jantadores[id].nome);
}

/**
 * @brief Ação de soltar os hashis (Atômico)
 */
static void liberar_hashis(int id)
{
    int hashi_esq = HASHI_ESQUERDA(id);
    int hashi_dir = HASHI_DIREITA(id);

    printk(" <- %s terminou de comer. Liberando hashis %d e %d\n",
           g_jantadores[id].nome, hashi_esq, hashi_dir);

    liberar_hashi(hashi_esq);
    liberar_hashi(hashi_dir);
}

/* Funções de simulação (pensar/comer) */
static void simular_pensamento(int id)
{
    printk("\n ... %s está pensando ...\n", g_jantadores[id].nome);
    k_msleep(800 + (k_cycle_get_32() % 300));
}

static void simular_refeicao(int id)
{
    g_jantadores[id].refeicoes_feitas++;
    printk("\n *** %s está COMENDO (Refeição %d/%d) ***\n",
           g_jantadores[id].nome,
           g_jantadores[id].refeicoes_feitas,
           MAX_REFEICOES);
    k_msleep(1000 + (k_cycle_get_32() % 300));
}

/* Ciclo de vida */
static void ciclo_de_vida_jantador(void *arg1, void *arg2, void *arg3)
{
    int id = (int)(intptr_t)arg1;

    for (int i = 0; i < MAX_REFEICOES; i++) {
        simular_pensamento(id);
        tentar_comer(id);
        simular_refeicao(id);
        liberar_hashis(id);
    }

    printk("\n >>> %s TERMINOU! (Satisfeito) <<<\n\n",
           g_jantadores[id].nome);
    atomic_inc(&g_jantadores_satisfeitos);
}

/* Thread Monitora */
static void thread_monitora(void *a, void *b, void *c)
{
    while (atomic_get(&g_jantadores_satisfeitos) < NUM_JANTADORES) {
        k_msleep(4000);
        printk("\n--- STATUS CHECK ---\n");
        for (int i = 0; i < NUM_JANTADORES; i++) {
            printk(" [%s] \t(Refeições: %d/%d)\n",
                   g_jantadores[i].nome,
                   g_jantadores[i].refeicoes_feitas,
                   MAX_REFEICOES);
        }
        printk("--------------------\n\n");
    }
    printk("\n*** TODOS OS CIENTISTAS ALMOÇARAM (Solução Flags) ***\n");
}


/* Main */
int main(void)
{
    printk("\n--- INICIANDO SIMULAÇÃO (Solução: Flags Atômicas) ---\n");

    /* 1. Inicializar as FLAGS (hashis) */
    printk("[INIT] %d flags atômicas (hashis) inicializadas (1=livre).\n",
           NUM_JANTADORES);
    for (int i = 0; i < NUM_JANTADORES; i++) {
        /*
         * CORREÇÃO: atomic_init() não é uma função de runtime.
         * Use atomic_set() para inicializar em tempo de execução.
         */
        atomic_set(&g_hashi_disponivel[i], 1); // 1 = livre
    }


    /* 2. Inicializar os JANTADORES (structs) */
    for (int i = 0; i < NUM_JANTADORES; i++) {
        g_jantadores[i].id = i;
        g_jantadores[i].nome = NOMES_JANTADORES[i];
        g_jantadores[i].refeicoes_feitas = 0;
    }
    printk("[INIT] %d jantadores inicializados.\n", NUM_JANTADORES);

    /* 3. Criar thread monitora */
    static K_THREAD_STACK_DEFINE(monitor_stack, 1024);
    static struct k_thread monitor_thr;
    k_thread_create(&monitor_thr, monitor_stack,
                    K_THREAD_STACK_SIZEOF(monitor_stack),
                    thread_monitora, NULL, NULL, NULL,
                    PRIORIDADE_JANTADOR - 1, 0, K_NO_WAIT);
    k_thread_name_set(&monitor_thr, "Monitor");

    /* 4. Criar threads dos jantadores */
    for (int i = 0; i < NUM_JANTADORES; i++) {
        k_thread_create(&threads_jantadores[i],
                        stacks_jantadores[i], TAM_STACK,
                        ciclo_de_vida_jantador,
                        (void *)(intptr_t)i, NULL, NULL,
                        PRIORIDADE_JANTADOR, 0, K_NO_WAIT);
        k_thread_name_set(&threads_jantadores[i], g_jantadores[i].nome);
    }

    printk("\n--- Simulação em andamento ---\n");
    k_sleep(K_FOREVER);
    return 0;
}