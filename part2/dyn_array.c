#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

typedef struct {
    float x, y;
} Point;

static Point* dyn_points = NULL;
static int dyn_size = 0;
static int dyn_capacity = 0;

void dyn_add_point(float x, float y) {
    if (dyn_size == dyn_capacity) {
        dyn_capacity = dyn_capacity == 0 ? 4 : dyn_capacity * 2;
        dyn_points = realloc(dyn_points, dyn_capacity * sizeof(Point));
    }
    dyn_points[dyn_size].x = x;
    dyn_points[dyn_size].y = y;
    dyn_size++;
}

int cmp(const void* a, const void* b) {
    Point* p1 = (Point*)a;
    Point* p2 = (Point*)b;
    if (p1->x != p2->x) return (p1->x > p2->x) - (p1->x < p2->x);
    return (p1->y > p2->y) - (p1->y < p2->y);
}

float cross(Point a, Point b, Point c) {
    return (a.x - c.x)*(b.y - c.y) - (a.y - c.y)*(b.x - c.x);
}

float convexHullArea(Point* pts, int n) {
    if (n < 3) return 0.0;
    qsort(pts, n, sizeof(Point), cmp);
    Point* hull = malloc(sizeof(Point) * 2 * n);
    int k = 0;
    for (int i = 0; i < n; ++i) {
        while (k >= 2 && cross(hull[k-2], hull[k-1], pts[i]) <= 0) k--;
        hull[k++] = pts[i];
    }
    for (int i = n - 2, t = k + 1; i >= 0; --i) {
        while (k >= t && cross(hull[k-2], hull[k-1], pts[i]) <= 0) k--;
        hull[k++] = pts[i];
    }
    k--;
    float area = 0.0;
    for (int i = 0; i < k; ++i) {
        Point p1 = hull[i];
        Point p2 = hull[(i+1)%k];
        area += (p1.x * p2.y - p2.x * p1.y);
    }
    free(hull);
    return fabs(area) / 2.0;
}

int main() {
    struct timespec start, end;
    int input_size = 100000;  
    srand(time(NULL));

   
    for (int i = 0; i < input_size; ++i) {
        float x = (float)rand() / RAND_MAX * 1000.0f;
        float y = (float)rand() / RAND_MAX * 1000.0f;
        dyn_add_point(x, y);
    }

    int runs = 1000;
    clock_gettime(CLOCK_MONOTONIC, &start);
    float area = 0.0;
    for (int r = 0; r < runs; r++) {
        area = convexHullArea(dyn_points, dyn_size);
    }
    clock_gettime(CLOCK_MONOTONIC, &end);

    long ns = (end.tv_sec - start.tv_sec) * 1000000000L +
              (end.tv_nsec - start.tv_nsec);

    printf("Dynamic Array Area = %.6f  Time for %d runs: %ld ns\n",
           area, runs, ns);

    free(dyn_points);
    return 0;
}
