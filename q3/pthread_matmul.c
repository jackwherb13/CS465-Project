#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <pthread.h>
#include <time.h>

#define N 1024
#define MAX_THREADS 64

int A[N][N], B[N][N];
uint32_t C[N][N];
int num_threads, tile_size;

void *multiply(void *arg) {
    int id = *(int *)arg;
    int start = id * N / num_threads;
    int end = (id + 1) * N / num_threads;

    if (tile_size == 0) {
        for (int i = start; i < end; i++) {
            for (int j = 0; j < N; j++) {
                uint32_t sum = 0;
                for (int k = 0; k < N; k++) {
                    sum += (uint32_t)A[i][k] * (uint32_t)B[k][j];
                }
                C[i][j] = sum;
            }
        }
    } else {
        for (int ii = start; ii < end; ii += tile_size) {
            int i_end = ii + tile_size;
            if (i_end > end) i_end = end;

            for (int jj = 0; jj < N; jj += tile_size) {
                int j_end = jj + tile_size;
                if (j_end > N) j_end = N;

                for (int kk = 0; kk < N; kk += tile_size) {
                    int k_end = kk + tile_size;
                    if (k_end > N) k_end = N;

                    for (int i = ii; i < i_end; i++) {
                        for (int j = jj; j < j_end; j++) {
                            for (int k = kk; k < k_end; k++) {
                                C[i][j] += (uint32_t)A[i][k] * (uint32_t)B[k][j];
                            }
                        }
                    }
                }
            }
        }
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 3) {
        printf("Usage: %s <threads> <tile_size (0 for no tiling)>\n", argv[0]);
        return 1;
    }

    num_threads = atoi(argv[1]);
    tile_size = atoi(argv[2]);
    if (num_threads < 1 || num_threads > MAX_THREADS || tile_size < 0) {
        printf("Invalid thread count or tile size\n");
        return 1;
    }

    srand(10);
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            A[i][j] = rand();
            B[i][j] = rand();
        }
    }

    pthread_t threads[MAX_THREADS];
    int ids[MAX_THREADS];
    struct timespec start, end;

    clock_gettime(CLOCK_MONOTONIC, &start);
    for (int i = 0; i < num_threads; i++) {
        ids[i] = i;
        if (pthread_create(&threads[i], NULL, multiply, &ids[i]) != 0) {
            printf("Could not create thread\n");
            return 1;
        }
    }
    for (int i = 0; i < num_threads; i++) {
        pthread_join(threads[i], NULL);
    }
    clock_gettime(CLOCK_MONOTONIC, &end);

    double seconds = (end.tv_sec - start.tv_sec) +
                     (end.tv_nsec - start.tv_nsec) / 1000000000.0;

    uint64_t checksum = 0;
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            checksum += C[i][j];
        }
    }

    printf("Pthreads,%d,%d,%.6f,%llu\n", num_threads, tile_size,
           seconds, (unsigned long long)checksum);
    return 0;
}
