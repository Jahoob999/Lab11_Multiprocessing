/// 
//  mandel.c
//  Based on example code found here:
//  https://users.cs.fiu.edu/~cpoellab/teaching/cop4610_fall22/project3.html
//
//  Converted to use jpg instead of BMP and other minor changes
//  
///
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <pthread.h>
#include "jpegrw.h"

typedef struct comp_args
{
	imgRawImage *img;
	double xmin;
	double xmax;
	double ymin;
	double ymax;
	int max;
	int start_row;
	int end_row;
} comp_args;

// local routines
static int iteration_to_color( int i, int max );
static int iterations_at_point( double x, double y, int max );
static void compute_image(void *arg);
static void show_help();


int main( int argc, char *argv[] )
{
	char c;

	// These are the default configuration values used
	// if no command line arguments are given.
	const char *outfile = "mandel.jpg";
	char filename[100];
	double xcenter = 0;
	double ycenter = 0;
	double xscale = 4;
	double yscale = 0; // calc later
	int    image_width = 1000;
	int    image_height = 1000;
	int    max = 1000;
	//variables for number of processors and threads set to 1 by default
	int    num_proc = 1;
	int    num_thread = 1;
	int    active_proc = 0;

	// For each command line argument given,
	// override the appropriate configuration value.

	while((c = getopt(argc,argv,"x:y:s:W:H:m:o:n:t:h"))!=-1) {
		switch(c) 
		{
			case 'x':
				xcenter = atof(optarg);
				break;
			case 'y':
				ycenter = atof(optarg);
				break;
			case 's':
				xscale = atof(optarg);
				break;
			case 'W':
				image_width = atoi(optarg);
				break;
			case 'H':
				image_height = atoi(optarg);
				break;
			case 'm':
				max = atoi(optarg);
				break;
			case 'o':
				outfile = optarg;
				break;
			case 'n':
				num_proc = atoi(optarg);
				if(num_proc < 1 || num_proc > 50)
				{
					printf("Invalid number of processors, setting to default of 1\n");
					num_proc = 1;
				}
				break;
			case 't':
				num_thread = atoi(optarg);
				if(num_thread < 1 || num_thread > 20)
				{
					printf("Invalid number of threads, setting to default of 1\n");
					num_thread = 1;
				}
				break;
			case 'h':
				show_help();
				exit(1);
				break;
		}
	}

	pthread_t threads[num_thread];
	

	for(int i = 0; i < 50; i++) 
	{
		xscale -= 0.05;
		max -= 1;
		sprintf(filename, "mandel_%d.jpg", i+1);
		outfile = filename;
		if(active_proc >= num_proc) 
		{
			wait(NULL);
			active_proc--;
		}
		int pid = fork();
		if(pid == 0)
		{
			// Calculate y scale based on x scale (settable) and image sizes in X and Y (settable)
			yscale = xscale / image_width * image_height;

			// Display the configuration of the image.
			printf("mandel: x=%lf y=%lf xscale=%lf yscale=%1f max=%d outfile=%s num_proc=%d num_thread=%d\n",xcenter,ycenter,xscale,yscale,max,outfile,num_proc,num_thread);

			// Create a raw image of the appropriate size.
			imgRawImage* img = initRawImage(image_width,image_height);

			// Fill it with a black
			setImageCOLOR(img,0);


			//to take advantage of threads the image is split into rows and each
			//thread computes a row. so if there are 4 threads the image is split
			//into 4 rows and each thread computes a row
			for(int j = 0; j < num_thread; j++)
			{
				//this is the height of a segment of the image that each thread will compute
				int seg_height = image_height / num_thread;
				//initialize arguments for thread
				comp_args *args = malloc(sizeof(comp_args));
				args->img = img;
				args->xmin = xcenter - xscale/2;
				args->xmax = xcenter + xscale/2;
				args->ymin = ycenter - yscale/2;
				args->ymax = ycenter + yscale/2;
				args->max = max;
				args->start_row = j * seg_height;
				if(j == num_thread - 1)
				{
					args->end_row = image_height - 1;
				}
				else
				{
					args->end_row = (j + 1) * seg_height - 1;
				}

				pthread_create(&threads[j], NULL, (void*)compute_image, (void*)args);
			}
			// Compute the Mandelbrot image
			//compute_image(img,xcenter-xscale/2,xcenter+xscale/2,ycenter-yscale/2,ycenter+yscale/2,max);
			
			for(int j = 0; j < num_thread; j++)
			{
				pthread_join(threads[j], NULL);
			}

			// Save the image in the stated file.
			storeJpegImageFile(img,outfile);

			// free the mallocs
			freeRawImage(img);



			exit(0);
		} else if(pid > 0)
		{
			active_proc++;
		}
	}
	while(active_proc > 0) 
	{
		wait(NULL);
		active_proc--;
	}

	return 0;
}




/*
Return the number of iterations at point x, y
in the Mandelbrot space, up to a maximum of max.
*/

int iterations_at_point( double x, double y, int max )
{
	double x0 = x;
	double y0 = y;

	int iter = 0;

	while( (x*x + y*y <= 4) && iter < max ) {

		double xt = x*x - y*y + x0;
		double yt = 2*x*y + y0;

		x = xt;
		y = yt;

		iter++;
	}

	return iter;
}

/*
Compute an entire Mandelbrot image, writing each point to the given bitmap.
Scale the image to the range (xmin-xmax,ymin-ymax), limiting iterations to "max"
*/

void compute_image(void *arg)
{
	comp_args *args = (comp_args*)arg;
	int i,j;

	//start_row and end_row are used to split the image into rows 
	//for each thread to compute
	int start_row = args->start_row;
	int end_row = args->end_row;

	int width = args->img->width;
	int height = args->img->height;

	// For every pixel in the image...

	for(j=start_row;j<=end_row;j++) {

		for(i=0;i<width;i++) {

			// Determine the point in x,y space for that pixel.
			double x = args->xmin + i*(args->xmax-args->xmin)/width;
			double y = args->ymin + j*(args->ymax-args->ymin)/height;

			// Compute the iterations at that point.
			int iters = iterations_at_point(x,y,args->max);

			// Set the pixel in the bitmap.
			setPixelCOLOR(args->img,i,j,iteration_to_color(iters,args->max));
		}
	}
	//free the malloced memory for the arguments at the end of function 
	//because we aren't able to access the arguments in the main program
	//after pthread_create is called
	free(arg);
}


/*
Convert a iteration number to a color.
Here, we just scale to gray with a maximum of imax.
Modify this function to make more interesting colors.
*/
int iteration_to_color( int iters, int max )
{
	int color = 0xFFFFFF*iters/(double)max;
	return color;
}


// Show help message
void show_help()
{
	printf("Use: mandel [options]\n");
	printf("Where options are:\n");
	printf("-m <max>    The maximum number of iterations per point. (default=1000)\n");
	printf("-x <coord>  X coordinate of image center point. (default=0)\n");
	printf("-y <coord>  Y coordinate of image center point. (default=0)\n");
	printf("-s <scale>  Scale of the image in Mandlebrot coordinates (X-axis). (default=4)\n");
	printf("-W <pixels> Width of the image in pixels. (default=1000)\n");
	printf("-H <pixels> Height of the image in pixels. (default=1000)\n");
	printf("-n <num_processors>    Number of processors to use. (default=1 must be in range [1,50])\n");
	printf("-t <num_threads>       Number of threads to use. (default=1 must be in range [1, 20])\n");
	printf("-o <file>   Set output file. (default=mandel.bmp)\n");
	printf("-h          Show this help text.\n");
	printf("\nSome examples are:\n");
	printf("mandel -x -0.5 -y -0.5 -s 0.2\n");
	printf("mandel -x -.38 -y -.665 -s .05 -m 100\n");
	printf("mandel -x 0.286932 -y 0.014287 -s .0005 -m 1000\n\n");
}
