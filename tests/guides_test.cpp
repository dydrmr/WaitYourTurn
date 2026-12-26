// Offline tests of the shapes that debug mode draws.
#include "../src/core/guides.h"

#include <cmath>
#include <cstdio>

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)
static bool close(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    guides::Ground g;
    g.pose.x = 100; g.pose.y = 200; g.pose.z = 10; g.pose.forwardX = 1; g.pose.forwardY = 0;  // facing east
    g.rise = 0.1f; g.below = 0.5f;
    const guides::Point p = guides::onRoad(g, 10, 2);  // right of east is south
    CHECK(close(p.x, 110)); CHECK(close(p.y, 198)); CHECK(close(p.z, 10.5f));

    // The outline agrees with what scene.cpp measures: length ahead, half the width to each side.
    for (const float to : {14.0f, -20.0f}) {
        const auto points = guides::area(g, 0, to, 1.8f);
        float least = 0, most = 0, side = 0;
        for (size_t i = 0; i < points.size(); ++i) {
            least = std::fmin(least, points[i].x - 100); most = std::fmax(most, points[i].x - 100);
            side = std::fmax(side, std::fabs(points[i].y - 200));
            if (i) CHECK(std::hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y) < 2.01f);
        }
        CHECK(close(least, std::fmin(0.0f, to))); CHECK(close(most, std::fmax(0.0f, to))); CHECK(close(side, 1.8f));
        CHECK(close(points.front().x, points.back().x)); CHECK(close(points.front().y, points.back().y));
    }
    CHECK(guides::ring({}, 1).size() == 13);

    // Behind the car: from its right over the back to its left, always as far away.
    const auto half = guides::behind(g, 50);
    CHECK(close(half.front().y, 150)); CHECK(close(half.back().y, 250)); CHECK(close(half[half.size() / 2].x, 50));
    for (const guides::Point& at : half) { CHECK(at.x < 100.01f); CHECK(close(std::hypot(at.x - 100, at.y - 200), 50)); }

    // A car's box: around its middle, turned with it, closed at the bottom and the top.
    const auto box = guides::carBox(g.pose);
    CHECK(box.size() == 6); CHECK(box[0].size() == 5); CHECK(box[2].size() == 2);
    float middleX = 0, middleY = 0;
    for (int i = 0; i < 4; ++i) {
        middleX += box[0][i].x / 4; middleY += box[0][i].y / 4;
        CHECK(close(std::fabs(box[0][i].x - 100), 2.4f)); CHECK(close(std::fabs(box[0][i].y - 200), 1));
        CHECK(box[0][i].z < 10); CHECK(box[1][i].z > 10);
    }
    CHECK(close(middleX, 100)); CHECK(close(middleY, 200)); CHECK(close(box[0][0].x, box[0][4].x));

    {   // An arrow: from the point to the tip, and the two wings behind the tip on either side.
        const auto a = guides::arrow({1, 2, 3}, 0, 1, 5); CHECK(a.size() == 5); CHECK(a[0].y == 2); CHECK(a[1].x == 1); CHECK(a[1].y == 7); CHECK(a[3].y == 7);
        CHECK(a[2].y < 7 && a[4].y < 7); CHECK((a[2].x - 1) * (a[4].x - 1) < 0); CHECK(a[4].z == 3);
    }
    std::printf(g_failed ? "%d checks failed\n" : "guides: all checks passed\n", g_failed);
    return g_failed != 0;
}
