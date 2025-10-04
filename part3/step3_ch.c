#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    double x, y;
} Point;

typedef struct {
    Point* points;
    int size;
    int capacity;
} Graph;

void init_graph(Graph* g) {
    g->capacity = 10;
    g->size = 0;
    g->points = malloc(g->capacity * sizeof(Point));
}

void free_graph(Graph* g) {
    free(g->points);
    g->points = NULL;
    g->size = 0;
    g->capacity = 0;
}

void clear_graph(Graph* g) {
    g->size = 0;
}

void add_point(Graph* g, double x, double y) {
    if (g->size >= g->capacity) {
        g->capacity *= 2;
        g->points = realloc(g->points, g->capacity * sizeof(Point));
    }
    g->points[g->size++] = (Point){x, y};
}

void remove_point(Graph* g, double x, double y) {
    for (int i = 0; i < g->size; ++i) {
        if (fabs(g->points[i].x - x) < 1e-6 && fabs(g->points[i].y - y) < 1e-6) {
            g->points[i] = g->points[g->size - 1];
            g->size--;
            return;
        }
    }
    fprintf(stderr, "Error: Point (%.2f, %.2f) not found in graph\n", x, y);
}

double cross(Point O, Point A, Point B) {
    return (A.x - O.x)*(B.y - O.y) - (A.y - O.y)*(B.x - O.x);
}

int compare_points(const void* a, const void* b) {
    Point* p1 = (Point*)a;
    Point* p2 = (Point*)b;
    if (p1->x != p2->x) return (p1->x < p2->x) ? -1 : 1;
    return (p1->y < p2->y) ? -1 : 1;
}

double convex_hull_area(Graph* g) {
    if (g->size < 3) return 0.0;

    Point* pts = malloc(g->size * sizeof(Point));
    memcpy(pts, g->points, g->size * sizeof(Point));
    qsort(pts, g->size, sizeof(Point), compare_points);

    Point* hull = malloc(2 * g->size * sizeof(Point));
    int k = 0;

    for (int i = 0; i < g->size; ++i) {
        while (k >= 2 && cross(hull[k-2], hull[k-1], pts[i]) <= 0) k--;
        hull[k++] = pts[i];
    }
    for (int i = g->size - 2, t = k+1; i >= 0; --i) {
        while (k >= t && cross(hull[k-2], hull[k-1], pts[i]) <= 0) k--;
        hull[k++] = pts[i];
    }

    double area = 0.0;
    for (int i = 0; i < k-1; ++i)
        area += (hull[i].x * hull[i+1].y - hull[i+1].x * hull[i].y);

    area = fabs(area) / 2.0;

    free(pts);
    free(hull);
    return area;
}

int main() {
    Graph graph;
    init_graph(&graph);

    char line[100];
    int expected_points = 0;
    int reading_points = 0;

    while (fgets(line, sizeof(line), stdin)) {
        // Check for Newgraph
        if (strncmp(line, "Newgraph", 8) == 0) {
            int n;
            if (sscanf(line, "Newgraph %d", &n) == 1) {
                clear_graph(&graph);
                expected_points = n;
                reading_points = 0;
            } else {
                fprintf(stderr, "Error: Invalid Newgraph format\n");
            }
        }

        // Check if we're in point-input mode
        else if (expected_points > 0 && reading_points < expected_points) {
            double x, y;
            if (sscanf(line, "%lf,%lf ", &x, &y) == 2){
                line[strcspn(line, "\r\n")] = 0;
                add_point(&graph, x, y);
                reading_points++;
            } else {
                fprintf(stderr, "Error: Invalid point format: %s", line);
            }
        }

        // User entered more points than allowed after Newgraph
        else if (expected_points > 0 && reading_points >= expected_points &&
                 sscanf(line, "%lf %lf", &(double){0}, &(double){0}) == 2) {
            fprintf(stderr, "Error: Cannot add more than %d points to the graph\n", expected_points);
        }

        // CH - Convex Hull
        else if (strcmp(line, "CH\n") == 0 || strcmp(line, "CH\r\n") == 0) {
            double area = convex_hull_area(&graph);
            printf("Area: %.6f\n", area);
        }

        // Newpoint
        else if (strncmp(line, "Newpoint", 8) == 0) {
            double x, y;
            if (sscanf(line, "Newpoint %lf,%lf", &x, &y) == 2) {
                add_point(&graph, x, y);
            } else {
                fprintf(stderr, "Error: Invalid Newpoint format: %s", line);
            }
        }

        // Removepoint
        else if (strncmp(line, "Removepoint", 11) == 0) {
            double x, y;
            if (sscanf(line, "Removepoint %lf,%lf", &x, &y) == 2) {
                remove_point(&graph, x, y);
            } else {
                fprintf(stderr, "Error: Invalid Removepoint format: %s", line);
            }
        }

        // Unknown command
        else {
            fprintf(stderr, "Error: Unknown command: %s", line);
        }
    }

    free_graph(&graph);
    return 0;
}
