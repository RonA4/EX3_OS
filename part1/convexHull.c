#include <stdio.h>
#include <stdlib.h>
#include <math.h>

typedef struct
{
    float x, y;
} Point;

int cmp(const void *a, const void *b)
{
    Point *p1 = (Point *)a;
    Point *p2 = (Point *)b;
    if (p1->x != p2->x)
        return (p1->x > p2->x) - (p1->x < p2->x);
    return (p1->y > p2->y) - (p1->y < p2->y);
}

float cross(Point a, Point b, Point c)
{
    return (a.x - c.x) * (b.y - c.y) - (a.y - c.y) * (b.x - c.x);
}

float convexHullArea(Point *pts, int n)
{
    if (n < 3)
        return 0.0;

    qsort(pts, n, sizeof(Point), cmp);

    Point *hull = malloc(sizeof(Point) * 2 * n);
    int k = 0;

    // Lower hull
    for (int i = 0; i < n; ++i)
    {
        while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0)
            k--;
        hull[k++] = pts[i];
    }

    // Upper hull
    for (int i = n - 2, t = k + 1; i >= 0; --i)
    {
        while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0)
            k--;
        hull[k++] = pts[i];
    }

    k--; // remove last point (duplicated start)

    float area = 0.0;
    for (int i = 0; i < k; ++i)
    {
        Point p1 = hull[i];
        Point p2 = hull[(i + 1) % k];
        area += (p1.x * p2.y - p2.x * p1.y);
    }

    free(hull);
    return fabs(area) / 2.0;
}

int main()
{
    int n;
    scanf("%d", &n);

    Point *points = malloc(sizeof(Point) * n);
    for (int i = 0; i < n; ++i)
    {
        scanf("%f,%f", &points[i].x, &points[i].y);
    }

    float area = convexHullArea(points, n);
    printf("%.6f\n", area);

    free(points);
    return 0;
}
