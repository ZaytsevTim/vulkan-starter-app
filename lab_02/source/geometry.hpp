#pragma once
#include <vector>
#include <cstdint>

struct Vertex {
    float pos[3];
    float normal[3];   // нормаль (лаба 2): генерируется процедурно
    float color[3];    // процедурный цвет вершины (лаба 1)
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
};

Mesh createDodecahedron();
Mesh createCube();
Mesh createPlane(float halfSize); // пол: квадрат в плоскости XZ, нормаль +Y

// Каркас конуса прожектора (для gizmo, topology = LINE_LIST):
// вершина в (0,0,0), основание радиуса 1 в плоскости z = -1, ось конуса = -Z
Mesh createConeLines(int segments = 24);
