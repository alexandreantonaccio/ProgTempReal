#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <math.h>
#include <unistd.h>
#include <string.h>
#include <sys/mman.h>
#include <sched.h>
#include <sys/utsname.h>

// ==========================================
// Definições e Constantes
// ==========================================
#define R 0.3
#define PI 3.14159265358979323846

// Períodos em nanossegundos
#define P_ROBOT 10000000L   // 10 ms
#define P_LIN   20000000L   // 20 ms
#define P_CTRL  30000000L   // 30 ms
#define P_MOD   30000000L   // 30 ms (para X e Y)
#define P_REF   50000000L   // 50 ms
#define P_LOG   10000000L   // 10 ms (gravação de dados)

#define MAX_SAMPLES 2500    // 20s / 10ms = 2000 amostras
#define MAX_STATS 2500

// ==========================================
// Estrutura de Dados Compartilhadas
// ==========================================
typedef struct {
    pthread_mutex_t lock;
    
    // Estados e Variáveis
    double x[3];       // [xc, yc, theta]
    double u[2];       // [v, omega]
    double v[2];       // [v1, v2]
    double y[2];       // [y1, y2]
    double ym[2];      // [ymx, ymy]
    double ref[2];     // [xref, yref]
    double alpha[2];   // [alpha1, alpha2]
    
    // Controle de Tempo
    volatile int running;
    struct timespec start_time;
    double sim_time;
    
    // Logs
    double log_time[MAX_SAMPLES];
    double log_y[MAX_SAMPLES][2];
    double log_ref[MAX_SAMPLES][2];
    double log_ym[MAX_SAMPLES][2];
    int log_count;
    
    // Estatísticas de Execução (Tempo em nanossegundos)
    long long exec_times_robot[MAX_STATS];
    long long exec_times_lin[MAX_STATS];
    long long exec_times_ctrl[MAX_STATS];
    long long exec_times_ref[MAX_STATS];
    long long exec_times_log[MAX_STATS];
    int count_robot;
    int count_lin;
    int count_ctrl;
    int count_ref;
    int count_log;

    // Atrasos de ativação das tarefas (Tempo em nanossegundos)
    long long activation_robot[MAX_STATS];
    long long activation_lin[MAX_STATS];
    long long activation_ctrl[MAX_STATS];
    long long activation_mod_x[MAX_STATS];
    long long activation_mod_y[MAX_STATS];
    long long activation_ref[MAX_STATS];
    long long activation_log[MAX_STATS];
    long long classic_jitter_robot[MAX_STATS];
    long long classic_jitter_lin[MAX_STATS];
    long long classic_jitter_ctrl[MAX_STATS];
    long long classic_jitter_mod_x[MAX_STATS];
    long long classic_jitter_mod_y[MAX_STATS];
    long long classic_jitter_ref[MAX_STATS];
    long long classic_jitter_log[MAX_STATS];
    int activation_count_robot;
    int activation_count_lin;
    int activation_count_ctrl;
    int activation_count_mod_x;
    int activation_count_mod_y;
    int activation_count_ref;
    int activation_count_log;
} SharedData;

// ==========================================
// Funções Auxiliares
// ==========================================
double get_time_sec(struct timespec *start) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - start->tv_sec) + (now.tv_nsec - start->tv_nsec) / 1e9;
}

long long get_time_ns(struct timespec *start) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - start->tv_sec) * 1000000000LL + (now.tv_nsec - start->tv_nsec);
}

void write_statistics(FILE *fp, const char *label, const double *values,
                      int count, const char *unit) {
    if (count <= 0) {
        fprintf(fp, "%s: sem amostras\n", label);
        return;
    }

    double mean = 0.0;
    double sum_squared_diff = 0.0;
    double min = values[0];
    double max = values[0];

    for (int i = 0; i < count; i++) {
        double delta = values[i] - mean;
        mean += delta / (i + 1);
        sum_squared_diff += delta * (values[i] - mean);
        if (values[i] < min) min = values[i];
        if (values[i] > max) max = values[i];
    }

    double variance = sum_squared_diff / count;
    fprintf(fp,
            "%s: n=%d, media=%.6f %s, variancia=%.6f %s^2, "
            "desvio_padrao=%.6f %s, minimo=%.6f %s, maximo=%.6f %s\n",
            label, count, mean, unit, variance, unit, sqrt(variance), unit,
            min, unit, max, unit);
}

void add_ns(struct timespec *t, long ns) {
    t->tv_nsec += ns;
    while (t->tv_nsec >= 1000000000L) {
        t->tv_nsec -= 1000000000L;
        t->tv_sec++;
    }
}

long long timespec_difference_ns(const struct timespec *later,
                                 const struct timespec *earlier) {
    long long diff = (later->tv_sec - earlier->tv_sec) * 1000000000LL;
    diff += later->tv_nsec - earlier->tv_nsec;
    return diff;
}

long long measure_activation_delay(const struct timespec *expected) {
    struct timespec actual;
    clock_gettime(CLOCK_MONOTONIC, &actual);
    long long delay = timespec_difference_ns(&actual, expected);
    return delay > 0 ? delay : 0;
}

void calculate_classic_activation_jitter(const long long *activation_delays,
                                         int count,
                                         long long *classic_jitter) {
    if (count <= 0) return;

    // Não existe ativação anterior para comparar na primeira amostra.
    classic_jitter[0] = 0;
    for (int i = 1; i < count; i++) {
        long long difference = activation_delays[i] - activation_delays[i - 1];
        classic_jitter[i] = llabs(difference);
    }
}

// ==========================================
// Threads de Simulação
// ==========================================

// (a) Simulação do robô (10ms)
void* thread_robot(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        struct timespec t0;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_robot[idx] = activation_delay;

        pthread_mutex_lock(&data->lock);
        double dt = P_ROBOT / 1e9;
        double th = data->x[2];
        data->x[0] += data->u[0] * cos(th) * dt;
        data->x[1] += data->u[0] * sin(th) * dt;
        data->x[2] += data->u[1] * dt;
        data->y[0] = data->x[0] + R * cos(data->x[2]);
        data->y[1] = data->x[1] + R * sin(data->x[2]);
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) data->exec_times_robot[idx++] = get_time_ns(&t0);

        add_ns(&next, P_ROBOT);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->count_robot = idx;
    data->activation_count_robot = idx;
    return NULL;
}

// (b) Malha de Linearização (20ms)
void* thread_linearization(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        struct timespec t0;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_lin[idx] = activation_delay;

        pthread_mutex_lock(&data->lock);
        double th = data->x[2];
        data->u[0] = cos(th) * data->v[0] + sin(th) * data->v[1];
        data->u[1] = (-sin(th) / R) * data->v[0] + (cos(th) / R) * data->v[1];
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) data->exec_times_lin[idx++] = get_time_ns(&t0);

        add_ns(&next, P_LIN);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->count_lin = idx;
    data->activation_count_lin = idx;
    return NULL;
}

// (c) Malha de Controle (30ms)
void* thread_control(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        struct timespec t0;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_ctrl[idx] = activation_delay;

        pthread_mutex_lock(&data->lock);
        double dymx = data->alpha[0] * (data->ref[0] - data->ym[0]);
        double dymy = data->alpha[1] * (data->ref[1] - data->ym[1]);
        data->v[0] = dymx + data->alpha[0] * (data->ym[0] - data->y[0]);
        data->v[1] = dymy + data->alpha[1] * (data->ym[1] - data->y[1]);
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) data->exec_times_ctrl[idx++] = get_time_ns(&t0);

        add_ns(&next, P_CTRL);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->count_ctrl = idx;
    data->activation_count_ctrl = idx;
    return NULL;
}

// (d) Modelo de referência X (30ms)
void* thread_ref_model_x(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_mod_x[idx++] = activation_delay;

        pthread_mutex_lock(&data->lock);
        data->ym[0] += data->alpha[0] * (data->ref[0] - data->ym[0]) * (P_MOD / 1e9);
        pthread_mutex_unlock(&data->lock);

        add_ns(&next, P_MOD);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->activation_count_mod_x = idx;
    return NULL;
}

// (e) Modelo de referência Y (30ms)
void* thread_ref_model_y(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_mod_y[idx++] = activation_delay;

        pthread_mutex_lock(&data->lock);
        data->ym[1] += data->alpha[1] * (data->ref[1] - data->ym[1]) * (P_MOD / 1e9);
        pthread_mutex_unlock(&data->lock);

        add_ns(&next, P_MOD);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->activation_count_mod_y = idx;
    return NULL;
}

// (f) Geração de referência (50ms)
void* thread_reference(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        struct timespec t0;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_ref[idx] = activation_delay;

        pthread_mutex_lock(&data->lock);
        double t = data->sim_time;
        data->ref[0] = 2.5 * cos(0.2 * PI * t);
        data->ref[1] = t < 10.0
            ? 2.5 * sin(0.2 * PI * t)
            : -2.5 * sin(0.2 * PI * t);
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) data->exec_times_ref[idx++] = get_time_ns(&t0);

        add_ns(&next, P_REF);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->count_ref = idx;
    data->activation_count_ref = idx;
    return NULL;
}

// (g) Interface / Gravação de Dados (10ms)
void* thread_logger(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    int idx = 0;

    while (data->running) {
        struct timespec t0;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        long long activation_delay = measure_activation_delay(&next);
        if (idx < MAX_STATS) data->activation_log[idx] = activation_delay;

        pthread_mutex_lock(&data->lock);
        data->sim_time = get_time_sec(&data->start_time);

        if (data->sim_time > 20.0) {
            data->running = 0;
        } else if (data->log_count < MAX_SAMPLES) {
            data->log_time[data->log_count] = data->sim_time;
            data->log_y[data->log_count][0] = data->y[0];
            data->log_y[data->log_count][1] = data->y[1];
            data->log_ref[data->log_count][0] = data->ref[0];
            data->log_ref[data->log_count][1] = data->ref[1];
            data->log_ym[data->log_count][0] = data->ym[0];
            data->log_ym[data->log_count][1] = data->ym[1];
            data->log_count++;
        }
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) data->exec_times_log[idx++] = get_time_ns(&t0);

        add_ns(&next, P_LOG);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    data->count_log = idx;
    data->activation_count_log = idx;
    return NULL;
}

// ==========================================
// Main
// ==========================================
int main(int argc, char *argv[]) {
    if (argc > 2) {
        fprintf(stderr, "Uso: %s [arquivo.txt]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const char *output_path = argc == 2 ? argv[1] : "dados_simulacao.txt";

    // Bloqueia paginas atuais sem impedir a alocacao das pilhas das threads.
    if (mlockall(MCL_CURRENT) == -1) {
        perror("Aviso: mlockall falhou. Rode como root para maior estabilidade RT");
    }

    SharedData data;
    memset(&data, 0, sizeof(SharedData));
    
    // 2. Configuração do Mutex com Priority Inheritance
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT);
    pthread_mutex_init(&data.lock, &attr);

    // Inicialização de variáveis
    data.alpha[0] = 3.0;
    data.alpha[1] = 3.0;
    data.running = 1;
    clock_gettime(CLOCK_MONOTONIC, &data.start_time);

    // 3. Criando Threads
    pthread_t threads[7];
    void *(*thread_functions[7])(void *) = {
        thread_robot, thread_linearization, thread_control,
        thread_ref_model_x, thread_ref_model_y, thread_reference,
        thread_logger
    };
    int threads_created = 0;
    for (int i = 0; i < 7; i++) {
        int error = pthread_create(&threads[i], NULL, thread_functions[i], &data);
        if (error != 0) {
            fprintf(stderr, "Erro ao criar thread %d: %s\n", i, strerror(error));
            data.running = 0;
            for (int j = 0; j < threads_created; j++) {
                pthread_join(threads[j], NULL);
            }
            pthread_mutex_destroy(&data.lock);
            return EXIT_FAILURE;
        }
        threads_created++;
    }

    printf("Simulacao em tempo real iniciada por 20 segundos...\n");

    // Aguardando término
    for (int i = 0; i < threads_created; i++) {
        pthread_join(threads[i], NULL);
    }

    calculate_classic_activation_jitter(data.activation_robot,
        data.activation_count_robot, data.classic_jitter_robot);
    calculate_classic_activation_jitter(data.activation_lin,
        data.activation_count_lin, data.classic_jitter_lin);
    calculate_classic_activation_jitter(data.activation_ctrl,
        data.activation_count_ctrl, data.classic_jitter_ctrl);
    calculate_classic_activation_jitter(data.activation_mod_x,
        data.activation_count_mod_x, data.classic_jitter_mod_x);
    calculate_classic_activation_jitter(data.activation_mod_y,
        data.activation_count_mod_y, data.classic_jitter_mod_y);
    calculate_classic_activation_jitter(data.activation_ref,
        data.activation_count_ref, data.classic_jitter_ref);
    calculate_classic_activation_jitter(data.activation_log,
        data.activation_count_log, data.classic_jitter_log);

    // 4. Salvando relatorio, estatisticas e dados para os graficos
    FILE *fp = fopen(output_path, "w");
    if (!fp) {
        perror("Erro ao salvar os dados");
        pthread_mutex_destroy(&data.lock);
        return EXIT_FAILURE;
    }

    struct utsname kernel_info;
    if (uname(&kernel_info) == 0) {
        fprintf(fp, "RELATORIO DA SIMULACAO\nKernel: %s %s\n",
                kernel_info.sysname, kernel_info.release);
    } else {
        fprintf(fp, "RELATORIO DA SIMULACAO\nKernel: indisponivel\n");
    }
    fprintf(fp, "Duracao prevista: 20 s\nAmostras registradas: %d\n\n",
            data.log_count);

    double values[MAX_SAMPLES];
    fprintf(fp, "ESTATISTICAS DAS POSICOES E REFERENCIAS\n");
    for (int i = 0; i < data.log_count; i++) values[i] = data.log_y[i][0];
    write_statistics(fp, "y1 (posicao X do robo)", values, data.log_count, "m");
    for (int i = 0; i < data.log_count; i++) values[i] = data.log_y[i][1];
    write_statistics(fp, "y2 (posicao Y do robo)", values, data.log_count, "m");
    for (int i = 0; i < data.log_count; i++) values[i] = data.log_ref[i][0];
    write_statistics(fp, "ref_x", values, data.log_count, "m");
    for (int i = 0; i < data.log_count; i++) values[i] = data.log_ref[i][1];
    write_statistics(fp, "ref_y", values, data.log_count, "m");
    for (int i = 0; i < data.log_count; i++) values[i] = data.log_ym[i][0];
    write_statistics(fp, "ymx (modelo de referencia X)", values,
                     data.log_count, "m");
    for (int i = 0; i < data.log_count; i++) values[i] = data.log_ym[i][1];
    write_statistics(fp, "ymy (modelo de referencia Y)", values,
                     data.log_count, "m");

    fprintf(fp, "\nESTATISTICAS DO TEMPO DE EXECUCAO DAS TAREFAS\n");
    fprintf(fp, "Unidade dos tempos: microssegundos (us); variancia em us^2\n");
    for (int i = 0; i < data.count_robot; i++)
        values[i] = data.exec_times_robot[i] / 1000.0;
    write_statistics(fp, "Tarefa robo", values, data.count_robot, "us");
    for (int i = 0; i < data.count_lin; i++)
        values[i] = data.exec_times_lin[i] / 1000.0;
    write_statistics(fp, "Tarefa linearizacao", values, data.count_lin, "us");
    for (int i = 0; i < data.count_ctrl; i++)
        values[i] = data.exec_times_ctrl[i] / 1000.0;
    write_statistics(fp, "Tarefa controle", values, data.count_ctrl, "us");
    for (int i = 0; i < data.count_ref; i++)
        values[i] = data.exec_times_ref[i] / 1000.0;
    write_statistics(fp, "Tarefa referencia", values, data.count_ref, "us");
    for (int i = 0; i < data.count_log; i++)
        values[i] = data.exec_times_log[i] / 1000.0;
    write_statistics(fp, "Tarefa logger", values, data.count_log, "us");

    fprintf(fp, "\nESTATISTICAS DO ATRASO DE ATIVACAO DAS TAREFAS\n");
    fprintf(fp, "Unidade dos atrasos: microssegundos (us); variancia em us^2\n");

    for (int i = 0; i < data.activation_count_robot; i++)
        values[i] = data.activation_robot[i] / 1000.0;
    write_statistics(fp, "Ativacao tarefa robo (janela 10 ms)", values,
                     data.activation_count_robot, "us");

    for (int i = 0; i < data.activation_count_lin; i++)
        values[i] = data.activation_lin[i] / 1000.0;
    write_statistics(fp, "Ativacao tarefa linearizacao (janela 20 ms)", values,
                     data.activation_count_lin, "us");

    for (int i = 0; i < data.activation_count_ctrl; i++)
        values[i] = data.activation_ctrl[i] / 1000.0;
    write_statistics(fp, "Ativacao tarefa controle (janela 30 ms)", values,
                     data.activation_count_ctrl, "us");

    for (int i = 0; i < data.activation_count_mod_x; i++)
        values[i] = data.activation_mod_x[i] / 1000.0;
    write_statistics(fp, "Ativacao modelo referencia X (janela 30 ms)", values,
                     data.activation_count_mod_x, "us");

    for (int i = 0; i < data.activation_count_mod_y; i++)
        values[i] = data.activation_mod_y[i] / 1000.0;
    write_statistics(fp, "Ativacao modelo referencia Y (janela 30 ms)", values,
                     data.activation_count_mod_y, "us");

    for (int i = 0; i < data.activation_count_ref; i++)
        values[i] = data.activation_ref[i] / 1000.0;
    write_statistics(fp, "Ativacao tarefa referencia (janela 50 ms)", values,
                     data.activation_count_ref, "us");

    for (int i = 0; i < data.activation_count_log; i++)
        values[i] = data.activation_log[i] / 1000.0;
    write_statistics(fp, "Ativacao tarefa logger (janela 10 ms)", values,
                     data.activation_count_log, "us");

    fprintf(fp, "\nESTATISTICAS DO JITTER CLASSICO DAS ATIVACOES\n");
    fprintf(fp, "Definicao: |atraso_atual - atraso_anterior|; unidade: microssegundos (us)\n");

    for (int i = 0; i < data.activation_count_robot; i++)
        values[i] = data.classic_jitter_robot[i] / 1000.0;
    write_statistics(fp, "Jitter classico tarefa robo (janela 10 ms)", values,
                     data.activation_count_robot, "us");

    for (int i = 0; i < data.activation_count_lin; i++)
        values[i] = data.classic_jitter_lin[i] / 1000.0;
    write_statistics(fp, "Jitter classico tarefa linearizacao (janela 20 ms)", values,
                     data.activation_count_lin, "us");

    for (int i = 0; i < data.activation_count_ctrl; i++)
        values[i] = data.classic_jitter_ctrl[i] / 1000.0;
    write_statistics(fp, "Jitter classico tarefa controle (janela 30 ms)", values,
                     data.activation_count_ctrl, "us");

    for (int i = 0; i < data.activation_count_mod_x; i++)
        values[i] = data.classic_jitter_mod_x[i] / 1000.0;
    write_statistics(fp, "Jitter classico modelo referencia X (janela 30 ms)", values,
                     data.activation_count_mod_x, "us");

    for (int i = 0; i < data.activation_count_mod_y; i++)
        values[i] = data.classic_jitter_mod_y[i] / 1000.0;
    write_statistics(fp, "Jitter classico modelo referencia Y (janela 30 ms)", values,
                     data.activation_count_mod_y, "us");

    for (int i = 0; i < data.activation_count_ref; i++)
        values[i] = data.classic_jitter_ref[i] / 1000.0;
    write_statistics(fp, "Jitter classico tarefa referencia (janela 50 ms)", values,
                     data.activation_count_ref, "us");

    for (int i = 0; i < data.activation_count_log; i++)
        values[i] = data.classic_jitter_log[i] / 1000.0;
    write_statistics(fp, "Jitter classico tarefa logger (janela 10 ms)", values,
                     data.activation_count_log, "us");

    fprintf(fp, "\nATIVACOES QUE EXCEDERAM A JANELA PERIODICA\n");

#define WRITE_EXCEEDED(label, array, count, period_ns) do { \
        int exceeded = 0; \
        long long max_delay = 0; \
        for (int j = 0; j < (count); j++) { \
            if ((array)[j] > (period_ns)) exceeded++; \
            if ((array)[j] > max_delay) max_delay = (array)[j]; \
        } \
        fprintf(fp, "%s: excedidas=%d, atraso_maximo=%.6f us\n", \
                (label), exceeded, max_delay / 1000.0); \
    } while (0)

    WRITE_EXCEEDED("Tarefa robo", data.activation_robot,
                   data.activation_count_robot, P_ROBOT);
    WRITE_EXCEEDED("Tarefa linearizacao", data.activation_lin,
                   data.activation_count_lin, P_LIN);
    WRITE_EXCEEDED("Tarefa controle", data.activation_ctrl,
                   data.activation_count_ctrl, P_CTRL);
    WRITE_EXCEEDED("Modelo referencia X", data.activation_mod_x,
                   data.activation_count_mod_x, P_MOD);
    WRITE_EXCEEDED("Modelo referencia Y", data.activation_mod_y,
                   data.activation_count_mod_y, P_MOD);
    WRITE_EXCEEDED("Tarefa referencia", data.activation_ref,
                   data.activation_count_ref, P_REF);
    WRITE_EXCEEDED("Tarefa logger", data.activation_log,
                   data.activation_count_log, P_LOG);

#undef WRITE_EXCEEDED

    fprintf(fp, "\n[DADOS_DA_SIMULACAO]\n");
    fprintf(fp, "time_s;y1_m;y2_m;ref_x_m;ref_y_m;ymx_m;ymy_m;jitter_robo_us;jitter_robo_classico_us\n");
    for (int i = 0; i < data.log_count; i++) {
        double jitter_us = i < data.activation_count_robot
            ? data.activation_robot[i] / 1000.0
            : 0.0;
        double classic_jitter_us = i < data.activation_count_robot
            ? data.classic_jitter_robot[i] / 1000.0
            : 0.0;
        fprintf(fp, "%.6f;%.9f;%.9f;%.9f;%.9f;%.9f;%.9f;%.6f;%.6f\n",
                data.log_time[i], data.log_y[i][0], data.log_y[i][1],
                data.log_ref[i][0], data.log_ref[i][1],
                data.log_ym[i][0], data.log_ym[i][1], jitter_us,
                classic_jitter_us);
    }
    fclose(fp);
    printf("Relatorio salvo em '%s'.\n", output_path);

    printf("\nSimulacao concluida.\n");
    
    pthread_mutex_destroy(&data.lock);
    return 0;
}