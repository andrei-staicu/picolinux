// picobuild shapes.cpp      classes, lambdas and the standard containers
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
struct Shape { virtual ~Shape() = default; virtual float area() const = 0; virtual std::string name() const = 0; };
struct Circle : Shape { float r; explicit Circle(float r) : r(r) {} float area() const override { return 3.14159f * r * r; } std::string name() const override { return "circle of " + std::to_string((int)r); } };
struct Square : Shape { float a; explicit Square(float a) : a(a) {} float area() const override { return a * a; } std::string name() const override { return "square of " + std::to_string((int)a); } };
static struct Hello { Hello() { puts("made before main"); } } hello;
int main(int argc, char **argv)
{
	std::vector<std::unique_ptr<Shape>> v; for (int i = 1; i < 5; i++) { v.push_back(std::make_unique<Circle>(i)); v.push_back(std::make_unique<Square>(i * 2)); }
	std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a->area() < b->area(); });
	for (auto &s : v) printf("%-14s %6.2f\n", s->name().c_str(), s->area());
	printf("%d arguments, %s\n", argc, argv[0]); return 0;
}
