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
// Estrutura de Dados Compartilhados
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
    int stats_count;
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

void add_ns(struct timespec *t, long ns) {
    t->tv_nsec += ns;
    while (t->tv_nsec >= 1000000000L) {
        t->tv_nsec -= 1000000000L;
        t->tv_sec++;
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

        pthread_mutex_lock(&data->lock);
        double dt = P_ROBOT / 1e9;
        double th = data->x[2];
        
        // Integração Euler
        data->x[0] += data->u[0] * cos(th) * dt;
        data->x[1] += data->u[0] * sin(th) * dt;
        data->x[2] += data->u[1] * dt;
        
        // Saída y(t)
        data->y[0] = data->x[0] + R * cos(data->x[2]);
        data->y[1] = data->x[1] + R * sin(data->x[2]);
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) {
            data->exec_times_robot[idx++] = get_time_ns(&t0);
        }

        add_ns(&next, P_ROBOT);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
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

        pthread_mutex_lock(&data->lock);
        double th = data->x[2];
        
        // L^-1(x) * v(t)
        // Como det(L) = R (constante), a inversa é analítica
        data->u[0] = cos(th) * data->v[0] + sin(th) * data->v[1];
        data->u[1] = (-sin(th) / R) * data->v[0] + (cos(th) / R) * data->v[1];
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) {
            data->exec_times_lin[idx++] = get_time_ns(&t0);
        }

        add_ns(&next, P_LIN);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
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

        pthread_mutex_lock(&data->lock);
        
        // Derivadas do modelo de referência (item 2 do PDF)
        double dymx = data->alpha[0] * (data->ref[0] - data->ym[0]);
        double dymy = data->alpha[1] * (data->ref[1] - data->ym[1]);
        
        // Lei de controle
        data->v[0] = dymx + data->alpha[0] * (data->ym[0] - data->y[0]);
        data->v[1] = dymy + data->alpha[1] * (data->ym[1] - data->y[1]);
        
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) {
            data->exec_times_ctrl[idx++] = get_time_ns(&t0);
        }

        add_ns(&next, P_CTRL);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    return NULL;
}

// (d) Modelo de referência X (30ms)
void* thread_ref_model_x(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    
    while (data->running) {
        pthread_mutex_lock(&data->lock);
        data->ym[0] += data->alpha[0] * (data->ref[0] - data->ym[0]) * (P_MOD / 1e9);
        pthread_mutex_unlock(&data->lock);
        
        add_ns(&next, P_MOD);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    return NULL;
}

// (e) Modelo de referência Y (30ms)
void* thread_ref_model_y(void* arg) {
    SharedData* data = (SharedData*)arg;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    
    while (data->running) {
        pthread_mutex_lock(&data->lock);
        data->ym[1] += data->alpha[1] * (data->ref[1] - data->ym[1]) * (P_MOD / 1e9);
        pthread_mutex_unlock(&data->lock);
        
        add_ns(&next, P_MOD);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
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
        
        pthread_mutex_lock(&data->lock);
        double t = data->sim_time;
        data->ref[0] = 2.5 * cos(0.2 * PI * t);
        if (t < 10.0) {
            data->ref[1] = 2.5 * sin(0.2 * PI * t);
        } else {
            data->ref[1] = -2.5 * sin(0.2 * PI * t);
        }
        pthread_mutex_unlock(&data->lock);

        if (idx < MAX_STATS) {
            data->exec_times_ref[idx++] = get_time_ns(&t0);
        }

        add_ns(&next, P_REF);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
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

        pthread_mutex_lock(&data->lock);
        data->sim_time = get_time_sec(&data->start_time);
        
        if (data->sim_time > 20.0) {
            data->running = 0; // Fim do horizonte de simulação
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

        if (idx < MAX_STATS) {
            data->exec_times_log[idx++] = get_time_ns(&t0);
        }

        add_ns(&next, P_LOG);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
    }
    return NULL;
}

// ==========================================
// Main
// ==========================================
int main(int argc, char *argv[]) {
    if (argc > 2) {
        fprintf(stderr, "Uso: %s [arquivo.csv]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const char *output_path = argc == 2 ? argv[1] : "dados_simulacao.csv";

    // 1. Bloqueio de Memória (Evita page faults no RT)
    if (mlockall(MCL_CURRENT | MCL_FUTURE) == -1) {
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
    pthread_t t_robot, t_lin, t_ctrl, t_mx, t_my, t_ref, t_log;
    
    pthread_create(&t_robot, NULL, thread_robot, &data);
    pthread_create(&t_lin, NULL, thread_linearization, &data);
    pthread_create(&t_ctrl, NULL, thread_control, &data);
    pthread_create(&t_mx, NULL, thread_ref_model_x, &data);
    pthread_create(&t_my, NULL, thread_ref_model_y, &data);
    pthread_create(&t_ref, NULL, thread_reference, &data);
    pthread_create(&t_log, NULL, thread_logger, &data);

    printf("Simulacao em tempo real iniciada por 20 segundos...\n");

    // Aguardando término
    pthread_join(t_log, NULL);
    pthread_join(t_robot, NULL);
    pthread_join(t_lin, NULL);
    pthread_join(t_ctrl, NULL);
    pthread_join(t_mx, NULL);
    pthread_join(t_my, NULL);
    pthread_join(t_ref, NULL);

    // 4. Salvando Dados para gerar gráficos no Python/MATLAB/Excel
    FILE *fp = fopen(output_path, "w");
    if (fp) {
        fprintf(fp, "time,y1,y2,ref_x,ref_y,ymx,ymy\n");
        for (int i = 0; i < data.log_count; i++) {
            fprintf(fp, "%f,%f,%f,%f,%f,%f,%f\n",
                    data.log_time[i], data.log_y[i][0], data.log_y[i][1],
                    data.log_ref[i][0], data.log_ref[i][1],
                    data.log_ym[i][0], data.log_ym[i][1]);
        }
        fclose(fp);
        printf("Dados salvos em '%s'.\n", output_path);
    } else {
        perror("Erro ao salvar os dados");
        pthread_mutex_destroy(&data.lock);
        return EXIT_FAILURE;
    }

    printf("\nSimulacao concluida.\n");
    
    // 5. Cálculo de Estatísticas (Jitter e Tempos)
    // (O código em Python/C pode ser estendido para calcular as variâncias aqui.
    // Por questões de brevidade, os dados brutos estão nos arrays).
    
    pthread_mutex_destroy(&data.lock);
    return 0;
}