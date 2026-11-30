#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <string.h>

#define SIZE 1024
#define MAX_THREADS 64

typedef struct {
	int **matrix_A;
	int **matrix_B;
	int **matrix_C;	//final answer
	// boundaries for each thread
	int first_row;	//includes first row
	int end_row;	//excludes last row
	int tile_size;  //width and height of each matrix block
	// Shared checkpoints for getting ready and starting.
	pthread_barrier_t *ready_barrier;
	pthread_barrier_t *start_barrier;
} ThreadData;


//wait for everyone to reach this checkpoint
void wait_at_barrier(pthread_barrier_t *barrier) {
	int err = pthread_barrier_wait(barrier);

	//either of these return val means success
	if (err != 0 && err != PTHREAD_BARRIER_SERIAL_THREAD) {
		fprintf(stderr, "pthread_barrier_wait: %s\n",strerror(err));
		exit(EXIT_FAILURE);
    	}
}

//smaller boundary.
int min_int(int a, int b) {
	return a < b ? a : b;
}

void *multiply(void *arg) {
	ThreadData *data = arg;

	int **A = data->matrix_A;
	int **B = data->matrix_B;
	int **C = data->matrix_C;
	int bs = data->tile_size;

	//wait until everyone is ready, then start together.
	wait_at_barrier(data->ready_barrier);
	wait_at_barrier(data->start_barrier);

	//zero my answer rows once before adding contributions.
	for (int i = data->first_row; i < data->end_row; i++) {
		for (int j = 0; j < SIZE; j++) {
            		C[i][j] = 0;
        	}
    	}

    //move through blocks within my assigned rows.
	for (int ii = data->first_row; ii < data->end_row; ii += bs) {
		int i_end = min_int(ii + bs, data->end_row);

		for (int jj = 0; jj < SIZE; jj += bs) {
            		int j_end = min_int(jj + bs, SIZE);
			//add each input block's contribution to this answer tile.
            		for (int kk = 0; kk < SIZE; kk += bs) {
                		int k_end = min_int(kk + bs, SIZE);

                		for (int i = ii; i < i_end; i++) {
                    			for (int j = jj; j < j_end; j++) {
                        			for (int k = kk; k < k_end; k++) {
                            				C[i][j] += A[i][k] * B[k][j];
                        			}
                    			}
                		}
            		}
        	}
    	}

	return NULL;
}


int **allocate(void){
	// allocating memory for the list of rows pointers
	int **matrix = malloc(SIZE * sizeof(*matrix));	//size of one row pointer = *matrix
	
	//if the alloc fails
	if (matrix == NULL){
		// perror prints out the msg and the descrip of the err
		perror("Matrix Allocation Failed.");
		exit(EXIT_FAILURE);	// same as exit(1)

	}
	// memory alloc fro each row of the answer matrix C
	for (int i =0; i<SIZE; i++){
		matrix[i] = malloc(SIZE * sizeof(*matrix[i]));
		
		//ensuring that the malloc worked
		if (matrix[i] == NULL){
			for(int j=0; j < i; j++){
				free(matrix[j]);
			
			}
			free(matrix);
			perror("Row Allocation Failed.");
			exit(EXIT_FAILURE);
		}	
	}
	
	return matrix;	// returning the pointer to matrix C answer matrix

}


// clean up func
void free_matrix(int **matrix){
	for(int i=0; i<SIZE; i++){
		free(matrix[i]);
	}
	// list of row pointers
	free(matrix);
}

// func for the matrix multiplication threads
void mm_pthreads(int **matrix_A, int **matrix_B, int **matrix_C, int num_threads, int tile_size){

	//arr for the threads, space for 16 max
	pthread_t threads[MAX_THREADS];	// pthreads uses pthread_t type tp recognoze a thread
	ThreadData data[MAX_THREADS];
	pthread_barrier_t ready_barrier;
	pthread_barrier_t start_barrier;
	//including all workers plus the main thread.
	int err = pthread_barrier_init(&ready_barrier, NULL, num_threads + 1);
	
	if (err != 0) {
		fprintf(stderr, "ready barrier init: %s\n", strerror(err));
		exit(EXIT_FAILURE);
    	}

	err = pthread_barrier_init(&start_barrier, NULL, num_threads + 1);

	if (err != 0) {
        	fprintf(stderr, "start barrier init: %s\n", strerror(err));
        	exit(EXIT_FAILURE);
    	}

	for(int t=0; t<num_threads; t++){
		data[t].matrix_A = matrix_A;
		data[t].matrix_B = matrix_B;
		data[t].matrix_C = matrix_C;
		data[t].tile_size = tile_size;
		data[t].first_row = t * SIZE/num_threads;
		data[t].end_row = (t+1) * SIZE/num_threads;
		data[t].ready_barrier = &ready_barrier;
        	data[t].start_barrier = &start_barrier;
	}

	for (int t=0; t<num_threads; t++){
	
		int err = pthread_create( &threads[t], NULL, multiply, &data[t]);

		if(err != 0){
			fprintf(stderr, "pthread_create: %s\n", strerror(err));
			exit(EXIT_FAILURE);
		}
	}

	//wait until every worker is ready
	wait_at_barrier(&ready_barrier);


	//releasing the workers to begin calculating
	wait_at_barrier(&start_barrier);

	for( int t=0; t<num_threads; t++){
		int err = pthread_join(threads[t], NULL);
		
		if(err != 0){
			fprintf(stderr, "pthread_join: %s\n", strerror(err));
			exit(EXIT_FAILURE);
		}
	}

	//the barriers are no longer needed
	pthread_barrier_destroy(&ready_barrier);
	pthread_barrier_destroy(&start_barrier);

}

//calculating ref answers
void reference_matmul(int **A, int **B, int **C) {
	for (int i = 0; i < SIZE; i++) {
		for (int j = 0; j < SIZE; j++) {
			C[i][j] = 0;
			
			for (int k = 0; k < SIZE; k++) {
			       	C[i][j] += A[i][k] * B[k][j];
            		}
        	}
    	}
}


int main(int argc, char *argv[]) {
   	 // I expect one argument after the program name: the thread count.
    	if (argc != 3) {
        	fprintf(stderr, "Usage: %s <1|2|4|8|16|32|64> <8|16|32|64|128>\n", argv[0]);
        	return EXIT_FAILURE;
    	}

    	// Convert the argument from text into a number.
    	// end points to anything left over after the number.
    	char *end;
    	long requested = strtol(argv[1], &end, 10);

    	// Reject extra characters or a thread count outside my planned tests.
    	if (*end != '\0' ||
        	(requested != 1 && requested != 2 &&
         	requested != 4 && requested != 8 && 
		requested != 16 && requested != 32 &&
		requested != 64)) {
        	fprintf(stderr, "Choose 1, 2, 4, 8, 16, 32, or 64 threads.\n");
        	return EXIT_FAILURE;
    	}

    	// The value is valid and small enough to store as an int.
    	int num_threads = (int)requested;



	//read tile size from the second arg
	char *tile_end;
	long requested_tile = strtol(argv[2], &tile_end, 10);

	if (*tile_end != '\0' || (requested_tile != 8 && requested_tile != 16 && requested_tile != 32 && requested_tile != 64 && requested_tile != 128)) {
		fprintf(stderr, "Choose tile size 8, 16, 32, 64, or 128.\n");
		return EXIT_FAILURE;
    	}

	int tile_size = (int)requested_tile;
	int rows_per_thread = SIZE / num_threads;

	//uses complete square tiles within each row section.
	if (rows_per_thread % tile_size != 0) {
		fprintf(stderr, "Configuration Excluded: Tile size %d does not evenly fit %d rows per worker.\n", tile_size, rows_per_thread);
		return EXIT_FAILURE;
    	}






    	// Reserve memory for the two inputs and the output matrix.
    	int **matrix_A = allocate();
    	int **matrix_B = allocate();
    	int **matrix_C = allocate();

    	// Use seed 10 as required, so each run starts with the same inputs.
    	srand(10);

    	// fill both input matrices with random integers
    	// C is set to zero cell by cell inside the worker function
	for (int i = 0; i < SIZE; i++) {
        	for (int j = 0; j < SIZE; j++) {
			// keeping the ints between 0-99 so no overflow
            		matrix_A[i][j] = rand() % 100;
            		matrix_B[i][j] = rand() % 100;
        	}
    	}

    	struct timespec start, finish;
	// timing the full multip call after input initialization
	if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
		perror("clock_gettime");
		exit(EXIT_FAILURE);
	}
	
	mm_pthreads(matrix_A, matrix_B, matrix_C, num_threads, tile_size);
	
	if (clock_gettime(CLOCK_MONOTONIC, &finish) != 0) {
		perror("clock_gettime");
		exit(EXIT_FAILURE);
	}

	//converting into secs
	double elapsed = (finish.tv_sec - start.tv_sec) + (finish.tv_nsec - start.tv_nsec) / 1000000000.0;


    	// Print the thread count and the measured multiplication time.
	printf("Threads: %d | Tile: %d | Time: %.6f seconds\n", num_threads, tile_size, elapsed);

    	// Show one output cell as a quick check.
    	// This alone does not verify the entire answer matrix.
    	printf("matrix_C[0][0]: %d\n", matrix_C[0][0]);

	
	//calc ref after the timed multip
	int **reference = allocate();
	reference_matmul(matrix_A, matrix_B, reference);

	int correct = 1;

	//check every cell, stopping at first mismatch
	for (int i = 0; i < SIZE && correct; i++) {
        	for (int j = 0; j < SIZE; j++) {
            		if (matrix_C[i][j] != reference[i][j]) {
                		printf("Mismatch at [%d][%d]: got %d, expected %d\n",
                       		i, j, matrix_C[i][j], reference[i][j]);
                		correct = 0;
                		break;
            		}
        	}
    	}

	printf("Verification: %s\n", correct ? "PASS" : "FAIL");
	free_matrix(reference);


    	// Release the allocated memory after timing is finished.
    	free_matrix(matrix_A);
    	free_matrix(matrix_B);
    	free_matrix(matrix_C);

    	// Report that the prog finished successfully
	return correct ? EXIT_SUCCESS : EXIT_FAILURE;
}





