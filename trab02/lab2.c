#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <string.h>

#define D 0.30
#define SIM_HORIZON 20.0
#define PI 3.14159265358979323846
#define MAX_LOGS 2500
#define MAX_JITTER_LOGS 3000

/* Os únicos dados trocados pelas duas threads são u e y. */
double u_shared[2] = {0.0, 0.0};
double y_shared[3] = {0.0, 0.0, 0.0};

pthread_mutex_t mtx_u = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mtx_y = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mtx_jitter = PTHREAD_MUTEX_INITIALIZER;

volatile int sim_running = 1;
struct timespec start_time;

typedef struct {
    double t;
    double u[2];
    double y[3];
} LogRecord;

typedef struct {
    double t;
    int task;
    double jitter_us;
} JitterRecord;

LogRecord logs[MAX_LOGS];
int log_count = 0;
JitterRecord jitter_logs[MAX_JITTER_LOGS];
int jitter_log_count = 0;

double get_elapsed_time(void);

long long timespec_difference_ns(const struct timespec *later,
                                 const struct timespec *earlier) {
    return (later->tv_sec - earlier->tv_sec) * 1000000000LL +
           (later->tv_nsec - earlier->tv_nsec);
}

void record_jitter(int task, const struct timespec *expected) {
    struct timespec actual;1
    clock_gettime(CLOCK_MONOTONIC, &actual);
    long long delay_ns = timespec_difference_ns(&actual, expected);
    if (delay_ns < 0)
        delay_ns = 0;

    pthread_mutex_lock(&mtx_jitter);
    if (jitter_log_count < MAX_JITTER_LOGS) {
        jitter_logs[jitter_log_count].t = get_elapsed_time();
        jitter_logs[jitter_log_count].task = task;
        jitter_logs[jitter_log_count].jitter_us = delay_ns / 1000.0;
        jitter_log_count++;
    }
    pthread_mutex_unlock(&mtx_jitter);
}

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
        record_jitter(1, &next_wakeup);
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
        if (current_time > SIM_HORIZON)
            break;

        record_jitter(2, &next_wakeup);
        double dt = current_time - last_time;
        last_time = current_time;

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

    size_t jitter_path_size = strlen(output_path) + sizeof(".jitter.tsv");
    char *jitter_path = malloc(jitter_path_size);
    if (!jitter_path) {
        perror("Erro ao alocar o caminho do arquivo de jitter");
        return EXIT_FAILURE;
    }
    snprintf(jitter_path, jitter_path_size, "%s.jitter.tsv", output_path);

    FILE *jitter_fp = fopen(jitter_path, "w");
    if (!jitter_fp) {
        perror("Erro ao criar o ficheiro de jitter");
        free(jitter_path);
        return EXIT_FAILURE;
    }
    fprintf(jitter_fp, "t\ttask\tjitter_us\n");
    for (int i = 0; i < jitter_log_count; i++) {
        fprintf(jitter_fp, "%.6f\tthread%d\t%.3f\n",
                jitter_logs[i].t,
                jitter_logs[i].task,
                jitter_logs[i].jitter_us);
    }
    fclose(jitter_fp);

    pthread_mutex_destroy(&mtx_u);
    pthread_mutex_destroy(&mtx_y);
    pthread_mutex_destroy(&mtx_jitter);
    printf("Simulação concluída. Dados gravados em '%s'.\n", output_path);
    printf("Amostras de jitter gravadas em '%s'.\n", jitter_path);
    free(jitter_path);
    return EXIT_SUCCESS;
}