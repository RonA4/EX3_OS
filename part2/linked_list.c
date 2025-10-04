#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

typedef struct {
    float x, y;
} Point;

typedef struct Node {
    float x, y;
    struct Node* next;
} Node;

static Node* list_head = NULL;

void list_add_point(float x, float y) {
    Node* new_node = malloc(sizeof(Node));
    new_node->x = x;
    new_node->y = y;
    new_node->next = list_head;
    list_head = new_node;
}

Point* list_to_array(int* out_size) {
    int size = 0;
    Node* tmp = list_head;
    while (tmp) {
        size++;
        tmp = tmp->next;
    }
    Point* arr = malloc(size * sizeof(Point));
    tmp = list_head;
    for (int i = size - 1; i >= 0; --i) {
        arr[i].x = tmp->x;
        arr[i].y = tmp->y;
        tmp = tmp->next;
    }
    *out_size = size;
    return arr;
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
        list_add_point(x, y);
    }

    int list_size;
    Point* list_arr = list_to_array(&list_size);

    int runs = 1000;
    clock_gettime(CLOCK_MONOTONIC, &start);
    float area = 0.0;
    for (int r = 0; r < runs; r++) {
        area = convexHullArea(list_arr, list_size);
    }
    clock_gettime(CLOCK_MONOTONIC, &end);

    long ns = (end.tv_sec - start.tv_sec) * 1000000000L +
              (end.tv_nsec - start.tv_nsec);

    printf("Linked List  Area = %.6f  Time for %d runs: %ld ns\n",
           area, runs, ns);

    free(list_arr);
    while (list_head) {
        Node* tmp = list_head;
        list_head = list_head->next;
        free(tmp);
    }
    return 0;
}
