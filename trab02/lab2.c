#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#define D 0.30
#define SIM_HORIZON 20.0
#define PI 3.14159265358979323846
#define MAX_LOGS 2500

/* Os únicos dados trocados pelas duas threads são u e y. */
double u_shared[2] = {0.0, 0.0};
double y_shared[3] = {0.0, 0.0, 0.0};

pthread_mutex_t mtx_u = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mtx_y = PTHREAD_MUTEX_INITIALIZER;

volatile int sim_running = 1;
struct timespec start_time;

typedef struct {
    double t;
    double u[2];
    double y[3];
} LogRecord;

LogRecord logs[MAX_LOGS];
int log_count = 0;

void add_ms(struct timespec *ts, long ms) {
    ts->tv_nsec += ms * 1000000L;
    ts->tv_sec += ts->tv_nsec / 1000000000L;
    ts->tv_nsec %= 1000000000L;
}

double get_elapsed_time(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - start_time.tv_sec) +
           (now.tv_nsec - start_time.tv_nsec) / 1e9;
}

/* Thread 1: gera u(t) e registra os dados. Período: 30 ms. */
void *thread1_func(void *arg) {
    (void)arg;
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);

    while (sim_running) {
        double t = get_elapsed_time();
        if (t > SIM_HORIZON) {
            sim_running = 0;
            break;
        }

        double u_local[2];
        if (t < 10.0) {
            u_local[0] = 1.0;
            u_local[1] = -0.2 * PI;
        } else {
            u_local[0] = 1.0;
            u_local[1] = 0.2 * PI;
        }

        pthread_mutex_lock(&mtx_u);
        u_shared[0] = u_local[0];
        u_shared[1] = u_local[1];
        pthread_mutex_unlock(&mtx_u);

        double y_local[3];
        pthread_mutex_lock(&mtx_y);
        y_local[0] = y_shared[0];
        y_local[1] = y_shared[1];
        y_local[2] = y_shared[2];
        pthread_mutex_unlock(&mtx_y);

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

/* Thread 2: integra o modelo da planta. Período: 50 ms. */
void *thread2_func(void *arg) {
    (void)arg;
    struct timespec next_wakeup;
    clock_gettime(CLOCK_MONOTONIC, &next_wakeup);

    double x[3] = {0.0, 0.0, 0.0};
    double last_time = get_elapsed_time();

    while (sim_running) {
        double current_time = get_elapsed_time();
        double dt = current_time - last_time;
        last_time = current_time;

        if (current_time > SIM_HORIZON)
            break;

        double u_local[2];
        pthread_mutex_lock(&mtx_u);
        u_local[0] = u_shared[0];
        u_local[1] = u_shared[1];
        pthread_mutex_unlock(&mtx_u);

        double dx0 = sin(x[2]) * u_local[0];
        double dx1 = cos(x[2]) * u_local[0];
        double dx2 = u_local[1];

        x[0] += dx0 * dt;
        x[1] += dx1 * dt;
        x[2] += dx2 * dt;

        double y_local[3];
        y_local[0] = x[0] + 0.5 * D * cos(x[2]);
        y_local[1] = x[1] + 0.5 * D * sin(x[2]);
        y_local[2] = x[2];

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

int main(int argc, char *argv[]) {
    if (argc > 2) {
        fprintf(stderr, "Uso: %s [arquivo.txt]\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *output_path = argc == 2 ? argv[1] : "dados_simulacao.txt";
    pthread_t thread1, thread2;

    clock_gettime(CLOCK_MONOTONIC, &start_time);

    if (pthread_create(&thread1, NULL, thread1_func, NULL) != 0) {
        perror("Erro ao criar a thread 1");
        return EXIT_FAILURE;
    }
    if (pthread_create(&thread2, NULL, thread2_func, NULL) != 0) {
        perror("Erro ao criar a thread 2");
        sim_running = 0;
        pthread_join(thread1, NULL);
        return EXIT_FAILURE;
    }

    pthread_join(thread1, NULL);
    pthread_join(thread2, NULL);

    FILE *fp = fopen(output_path, "w");
    if (!fp) {
        perror("Erro ao criar o ficheiro de saída");
        return EXIT_FAILURE;
    }

    fprintf(fp, "t\tu1\tu2\ty1\ty2\ty3\n");
    for (int i = 0; i < log_count; i++) {
        fprintf(fp, "%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\n",
                logs[i].t,
                logs[i].u[0], logs[i].u[1],
                logs[i].y[0], logs[i].y[1], logs[i].y[2]);
    }
    fclose(fp);

    pthread_mutex_destroy(&mtx_u);
    pthread_mutex_destroy(&mtx_y);
    printf("Simulação concluída. Dados gravados em '%s'.\n", output_path);
    return EXIT_SUCCESS;
}