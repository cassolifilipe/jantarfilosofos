/*
* ALMOÇO DOS CIENTISTAS (Solução com Mutex por Hashi)
*
* - Cada hashi é um k_mutex.
* - Para comer, o cientista deve dar 'lock' em dois mutexes.
* - RISCO DE DEADLOCK: Se todos pegarem o hashi da esquerda
* primeiro,
* ninguém consegue pegar o da direita.
*
* - SOLUÇÃO: Quebra de simetria. O último cientista
* (ID 4) pega o hashi da DIREITA primeiro.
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

/*
* CORREÇÃO: A definição da struct foi movida para ANTES
* de ser usada.
*/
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
* Um array de mutexes, onde cada mutex representa UM hashi.
*/
static struct k_mutex g_mutex_hashis[NUM_JANTADORES];

/* Stacks e TIDs */
K_THREAD_STACK_ARRAY_DEFINE(stacks_jantadores, NUM_JANTADORES, TAM_STACK);
static struct k_thread threads_jantadores[NUM_JANTADORES];

/* Macros de vizinhos */
#define HASHI_ESQUERDA(i) (i)
#define HASHI_DIREITA(i) (((i) + 1) % NUM_JANTADORES)

/**
* @brief Ação de pegar os hashis (Mutexes)
*
* IMPLEMENTA A PREVENÇÃO DE DEADLOCK:
* O último cientista (id == NUM_JANTADORES - 1) pega
* o hashi da DIREITA primeiro.
* Todos os outros pegam o da ESQUERDA primeiro.
*/
static void tentar_comer(int id)
{
int hashi_esq = HASHI_ESQUERDA(id);
int hashi_dir = HASHI_DIREITA(id);

printk(" -> %s quer comer. (Precisa dos hashis %d e %d)\n",
g_jantadores[id].nome, hashi_esq, hashi_dir);

if (id == (NUM_JANTADORES - 1)) {
/*
* ESTRATÉGIA ANTI-DEADLOCK (Cientista "Canhoto")
* Pega o da DIREITA primeiro
*/
printk(" [%s] (Anti-deadlock) Tenta pegar hashi DIREITO (%d)\n",
g_jantadores[id].nome, hashi_dir);
k_mutex_lock(&g_mutex_hashis[hashi_dir], K_FOREVER);
printk(" [%s] ✓ Pegou hashi DIREITO (%d)\n",
g_jantadores[id].nome, hashi_dir);

k_msleep(50); // Força uma pequena espera para expor race conditions

printk(" [%s] Tenta pegar hashi ESQUERDO (%d)\n",
g_jantadores[id].nome, hashi_esq);
k_mutex_lock(&g_mutex_hashis[hashi_esq], K_FOREVER);
printk(" [%s] ✓ Pegou hashi ESQUERDO (%d)\n",
g_jantadores[id].nome, hashi_esq);

} else {
/*
* ESTRATÉGIA PADRÃO (Cientista "Destro")
* Pega o da ESQUERDA primeiro
*/
printk(" [%s] Tenta pegar hashi ESQUERDO (%d)\n",
g_jantadores[id].nome, hashi_esq);
k_mutex_lock(&g_mutex_hashis[hashi_esq], K_FOREVER);
printk(" [%s] ✓ Pegou hashi ESQUERDO (%d)\n",
g_jantadores[id].nome, hashi_esq);

k_msleep(50); // Força uma pequena espera para expor race conditions

printk(" [%s] Tenta pegar hashi DIREITO (%d)\n",
g_jantadores[id].nome, hashi_dir);
k_mutex_lock(&g_mutex_hashis[hashi_dir], K_FOREVER);
printk(" [%s] ✓ Pegou hashi DIREITO (%d)\n",
g_jantadores[id].nome, hashi_dir);
}

printk(" [%s] CONSEGUIU! Pegou ambos os hashis. \n",
g_jantadores[id].nome);
}

/**
* @brief Ação de soltar os hashis (Mutexes)
* A ordem de 'unlock' não importa
*/
static void liberar_hashis(int id)
{
int hashi_esq = HASHI_ESQUERDA(id);
int hashi_dir = HASHI_DIREITA(id);

printk(" <- %s terminou de comer. Liberando hashis %d e %d\n",
g_jantadores[id].nome, hashi_esq, hashi_dir);

k_mutex_unlock(&g_mutex_hashis[hashi_esq]);
k_mutex_unlock(&g_mutex_hashis[hashi_dir]);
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
printk("\n*** TODOS OS CIENTISTAS ALMOÇARAM (Solução Mutex) ***\n");
}

/* Main */
int main(void)
{
printk("\n--- INICIANDO SIMULAÇÃO (Solução: Mutex por Hashi) ---\n");

/* 1. Inicializar os MUTEXES (hashis) */
for (int i = 0; i < NUM_JANTADORES; i++) {
k_mutex_init(&g_mutex_hashis[i]);
}
printk("[INIT] %d mutexes (hashis) inicializados.\n", NUM_JANTADORES);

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