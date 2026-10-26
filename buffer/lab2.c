#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#define D 0.30 // Diâmetro de 30cm convertido para metros
#define SIM_HORIZON 20.0
#define PI 3.14159265358979323846

// Variáveis partilhadas (únicas trocas de dados permitidas)
double u_shared[2] = {0.0, 0.0};
double y_shared[3] = {0.0, 0.0, 0.0};

// Mutexes para exclusão mútua
pthread_mutex_t mtx_u = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mtx_y = PTHREAD_MUTEX_INITIALIZER;

// Controlo de simulação
int sim_running = 1;
struct timespec start_time;

// Estrutura para armazenar logs da Thread 1
typedef struct {
    double t;
    double u[2];
    double y[3];
} LogRecord;

#define MAX_LOGS 1000
LogRecord logs[MAX_LOGS];
int log_count = 0;

// Função auxiliar para somar milissegundos a um timespec
void add_ms(struct timespec *ts, long ms) {
    ts->tv_nsec += ms * 1000000L;
    ts->tv_sec += ts->tv_nsec / 1000000000L;
    ts->tv_nsec %= 1000000000L;
}

// Retorna o tempo decorrido em segundos desde o início
double get_elapsed_time() {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - start_time.tv_sec) + (now.tv_nsec - start_time.tv_nsec) / 1e9;
}

// THREAD 1: Geração de u(t) e armazenamento (Período: 30ms)
void* thread1_func(void* arg) {
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);

    while (sim_running) {
        double t = get_elapsed_time();
        if (t > SIM_HORIZON) {
            sim_running = 0;
            break;
        }

        double u_local[2] = {0.0, 0.0};
        
        // Determina u(t) com base no tempo
        if (t >= 0 && t < 10.0) {
            u_local[0] = 1.0;
            u_local[1] = -0.2 * PI;
        } else if (t >= 10.0) {
            u_local[0] = 1.0;
            u_local[1] = 0.2 * PI;
        }

        // Escreve u(t)
        pthread_mutex_lock(&mtx_u);
        u_shared[0] = u_local[0];
        u_shared[1] = u_local[1];
        pthread_mutex_unlock(&mtx_u);

        // Lê y(t)
        double y_local[3];
        pthread_mutex_lock(&mtx_y);
        y_local[0] = y_shared[0];
        y_local[1] = y_shared[1];
        y_local[2] = y_shared[2];
        pthread_mutex_unlock(&mtx_y);

        // Armazena registo
        if (log_count < MAX_LOGS) {
            logs[log_count].t = t;
            logs[log_count].u[0] = u_local[0];
            logs[log_count].u[1] = u_local[1];
            logs[log_count].y[0] = y_local[0];
            logs[log_count].y[1] = y_local[1];
            logs[log_count].y[2] = y_local[2];
            log_count++;
        }

        add_ms(&next_wakeup, 30);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, NULL);
    }
    return NULL;
}

// THREAD 2: Simulação da Planta (Período: 50ms)
void* thread2_func(void* arg) {
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);
    
    double x[3] = {0.0, 0.0, 0.0}; // Estado inicial x(t) = [xc, yc, theta]
    double last_time = get_elapsed_time();

    while (sim_running) {
        double current_time = get_elapsed_time();
        double dt = current_time - last_time; // Passo de integração
        last_time = current_time;

        if (current_time > SIM_HORIZON) break;

        // Lê u(t)
        double u_local[2];
        pthread_mutex_lock(&mtx_u);
        u_local[0] = u_shared[0];
        u_local[1] = u_shared[1];
        pthread_mutex_unlock(&mtx_u);

        // Integração de Euler para x(t)
        double dx0 = sin(x[2]) * u_local[0];
        double dx1 = cos(x[2]) * u_local[0];
        double dx2 = u_local[1];

        x[0] += dx0 * dt;
        x[1] += dx1 * dt;
        x[2] += dx2 * dt;

        // Cálculo da saída y(t) na frente do robô
        double y_local[3];
        y_local[0] = x[0] + 0.5 * D * cos(x[2]);
        y_local[1] = x[1] + 0.5 * D * sin(x[2]);
        y_local[2] = x[2];

        // Escreve y(t)
        pthread_mutex_lock(&mtx_y);
        y_shared[0] = y_local[0];
        y_shared[1] = y_local[1];
        y_shared[2] = y_local[2];
        pthread_mutex_unlock(&mtx_y);

        add_ms(&next_wakeup, 50);
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_wakeup, NULL);
    }
    return NULL;
}

int main() {
    pthread_t thread1, thread2;

    clock_gettime(CLOCK_MONOTONIC, &start_time);

    // Inicialização das threads
    pthread_create(&thread1, NULL, thread1_func, NULL);
    pthread_create(&thread2, NULL, thread2_func, NULL);

    // Aguarda conclusão do horizonte de simulação
    pthread_join(thread1, NULL);
    pthread_join(thread2, NULL);

    // Geração do ficheiro ASCII (separado por tabulações)
    FILE *f = fopen("saida_simulacao.txt", "w");
    if (f != NULL) {
        fprintf(f, "t\tu1\tu2\ty1\ty2\ty3\n");
        for (int i = 0; i < log_count; i++) {
            fprintf(f, "%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\n",
                    logs[i].t, 
                    logs[i].u[0], logs[i].u[1], 
                    logs[i].y[0], logs[i].y[1], logs[i].y[2]);
        }
        fclose(f);
    } else {
        printf("Erro ao criar o ficheiro de saída.\n");
    }

    return 0;
}