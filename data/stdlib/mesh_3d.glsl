// hypershader Standard Library - 3D Mesh Rendering
// Advanced mesh loading, processing, and rendering beyond SDFs

#ifndef _STDLIB_MESH_3D_H_
#define _STDLIB_MESH_3D_H_

// === MESH DATA STRUCTURES ===

// Vertex structure
struct Vertex3D {
    float3 position;
    float3 normal;
    float2 uv;
    float3 tangent;
    float3 bitangent;
    float4 color;
};

// Triangle structure
struct Triangle3D {
    Vertex3D v0;
    Vertex3D v1;
    Vertex3D v2;
    float3 normal;
    float area;
};

// Mesh structure
struct Mesh3D {
    // OBS drops array members. Twelve slots cover the native cube and octahedron.
    Triangle3D t0;
    Triangle3D t1;
    Triangle3D t2;
    Triangle3D t3;
    Triangle3D t4;
    Triangle3D t5;
    Triangle3D t6;
    Triangle3D t7;
    Triangle3D t8;
    Triangle3D t9;
    Triangle3D t10;
    Triangle3D t11;
    int triangle_count;
    float3 bounds_min;
    float3 bounds_max;
    float3 center;
    float radius;
};

// Instance structure for instanced rendering
struct MeshInstance3D {
    float4x4 transform;
    float3 color;
    float metallic;
    float roughness;
    bool visible;
};

// The native effect parser does not retain array parameters or struct fields.
struct MeshInstances3D {
    MeshInstance3D i0;
    MeshInstance3D i1;
    MeshInstance3D i2;
    MeshInstance3D i3;
    MeshInstance3D i4;
    MeshInstance3D i5;
    MeshInstance3D i6;
    MeshInstance3D i7;
    MeshInstance3D i8;
    MeshInstance3D i9;
    MeshInstance3D i10;
    MeshInstance3D i11;
    MeshInstance3D i12;
    MeshInstance3D i13;
    MeshInstance3D i14;
    MeshInstance3D i15;
};

// Put this first in the pixel entry point. The OBS effect compiler emits
// structs in first-use order and does not resolve nested type dependencies.
#define HS_MESH_DECLARE_TYPES Vertex3D hsMeshVertexType; Triangle3D hsMeshTriangleType; MeshInstance3D hsMeshInstanceType;

// The index must refer to an initialized triangle below triangle_count.
Triangle3D meshTriangleAt(Mesh3D mesh, int index) {
    if (index == 1) return mesh.t1;
    if (index == 2) return mesh.t2;
    if (index == 3) return mesh.t3;
    if (index == 4) return mesh.t4;
    if (index == 5) return mesh.t5;
    if (index == 6) return mesh.t6;
    if (index == 7) return mesh.t7;
    if (index == 8) return mesh.t8;
    if (index == 9) return mesh.t9;
    if (index == 10) return mesh.t10;
    if (index == 11) return mesh.t11;
    return mesh.t0;
}

void meshSetTriangle(inout Mesh3D mesh, int index, Triangle3D tri) {
    if (index == 0) mesh.t0 = tri;
    else if (index == 1) mesh.t1 = tri;
    else if (index == 2) mesh.t2 = tri;
    else if (index == 3) mesh.t3 = tri;
    else if (index == 4) mesh.t4 = tri;
    else if (index == 5) mesh.t5 = tri;
    else if (index == 6) mesh.t6 = tri;
    else if (index == 7) mesh.t7 = tri;
    else if (index == 8) mesh.t8 = tri;
    else if (index == 9) mesh.t9 = tri;
    else if (index == 10) mesh.t10 = tri;
    else if (index == 11) mesh.t11 = tri;
}

MeshInstance3D meshInstanceAt(MeshInstances3D instances, int index) {
    if (index == 1) return instances.i1;
    if (index == 2) return instances.i2;
    if (index == 3) return instances.i3;
    if (index == 4) return instances.i4;
    if (index == 5) return instances.i5;
    if (index == 6) return instances.i6;
    if (index == 7) return instances.i7;
    if (index == 8) return instances.i8;
    if (index == 9) return instances.i9;
    if (index == 10) return instances.i10;
    if (index == 11) return instances.i11;
    if (index == 12) return instances.i12;
    if (index == 13) return instances.i13;
    if (index == 14) return instances.i14;
    if (index == 15) return instances.i15;
    return instances.i0;
}

// === MESH CREATION UTILITIES ===

Vertex3D makeMeshVertex(float3 position, float3 normal, float2 uv,
                        float3 tangent, float3 bitangent, float4 color) {
    Vertex3D v;
    v.position = position;
    v.normal = normal;
    v.uv = uv;
    v.tangent = tangent;
    v.bitangent = bitangent;
    v.color = color;
    return v;
}

Triangle3D makeMeshTriangle(Vertex3D a, Vertex3D b, Vertex3D c) {
    Triangle3D triangle;
    triangle.v0 = a;
    triangle.v1 = b;
    triangle.v2 = c;
    float3 crossProduct = cross(b.position - a.position, c.position - a.position);
    float twiceArea = length(crossProduct);
    triangle.normal = twiceArea > 0.0 ? crossProduct / twiceArea : float3(0.0);
    triangle.area = twiceArea * 0.5;
    return triangle;
}

// Create a simple cube mesh
Mesh3D createCubeMesh(float size) {
    Mesh3D mesh;
    mesh.triangle_count = 12; // 6 faces * 2 triangles each

    float halfSize = size * 0.5;
    float3 positions[8];
    positions[0] = float3(-halfSize, -halfSize, -halfSize);
    positions[1] = float3( halfSize, -halfSize, -halfSize);
    positions[2] = float3( halfSize,  halfSize, -halfSize);
    positions[3] = float3(-halfSize,  halfSize, -halfSize);
    positions[4] = float3(-halfSize, -halfSize,  halfSize);
    positions[5] = float3( halfSize, -halfSize,  halfSize);
    positions[6] = float3( halfSize,  halfSize,  halfSize);
    positions[7] = float3(-halfSize,  halfSize,  halfSize);

    float2 uvs[4];
    uvs[0] = float2(0.0, 0.0);
    uvs[1] = float2(1.0, 0.0);
    uvs[2] = float2(1.0, 1.0);
    uvs[3] = float2(0.0, 1.0);

    // Front face (Z+)
    mesh.t0.v0 = makeMeshVertex(positions[4], float3(0.0, 0.0, 1.0), uvs[0], float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t0.v1 = makeMeshVertex(positions[5], float3(0.0, 0.0, 1.0), uvs[1], float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t0.v2 = makeMeshVertex(positions[6], float3(0.0, 0.0, 1.0), uvs[2], float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));

    mesh.t1.v0 = makeMeshVertex(positions[4], float3(0.0, 0.0, 1.0), uvs[0], float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t1.v1 = makeMeshVertex(positions[6], float3(0.0, 0.0, 1.0), uvs[2], float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t1.v2 = makeMeshVertex(positions[7], float3(0.0, 0.0, 1.0), uvs[3], float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));

    // Back face (Z-)
    mesh.t2.v0 = makeMeshVertex(positions[1], float3(0.0, 0.0, -1.0), uvs[0], float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t2.v1 = makeMeshVertex(positions[0], float3(0.0, 0.0, -1.0), uvs[1], float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t2.v2 = makeMeshVertex(positions[3], float3(0.0, 0.0, -1.0), uvs[2], float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));

    mesh.t3.v0 = makeMeshVertex(positions[1], float3(0.0, 0.0, -1.0), uvs[0], float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t3.v1 = makeMeshVertex(positions[3], float3(0.0, 0.0, -1.0), uvs[2], float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t3.v2 = makeMeshVertex(positions[2], float3(0.0, 0.0, -1.0), uvs[3], float3(-1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float4(1.0));

    // Left face (X-)
    mesh.t4.v0 = makeMeshVertex(positions[0], float3(-1.0, 0.0, 0.0), uvs[0], float3(0.0, 0.0, -1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t4.v1 = makeMeshVertex(positions[4], float3(-1.0, 0.0, 0.0), uvs[1], float3(0.0, 0.0, -1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t4.v2 = makeMeshVertex(positions[7], float3(-1.0, 0.0, 0.0), uvs[2], float3(0.0, 0.0, -1.0), float3(0.0, 1.0, 0.0), float4(1.0));

    mesh.t5.v0 = makeMeshVertex(positions[0], float3(-1.0, 0.0, 0.0), uvs[0], float3(0.0, 0.0, -1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t5.v1 = makeMeshVertex(positions[7], float3(-1.0, 0.0, 0.0), uvs[2], float3(0.0, 0.0, -1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t5.v2 = makeMeshVertex(positions[3], float3(-1.0, 0.0, 0.0), uvs[3], float3(0.0, 0.0, -1.0), float3(0.0, 1.0, 0.0), float4(1.0));

    // Right face (X+)
    mesh.t6.v0 = makeMeshVertex(positions[5], float3(1.0, 0.0, 0.0), uvs[0], float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t6.v1 = makeMeshVertex(positions[1], float3(1.0, 0.0, 0.0), uvs[1], float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t6.v2 = makeMeshVertex(positions[2], float3(1.0, 0.0, 0.0), uvs[2], float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 0.0), float4(1.0));

    mesh.t7.v0 = makeMeshVertex(positions[5], float3(1.0, 0.0, 0.0), uvs[0], float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t7.v1 = makeMeshVertex(positions[2], float3(1.0, 0.0, 0.0), uvs[2], float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 0.0), float4(1.0));
    mesh.t7.v2 = makeMeshVertex(positions[6], float3(1.0, 0.0, 0.0), uvs[3], float3(0.0, 0.0, 1.0), float3(0.0, 1.0, 0.0), float4(1.0));

    // Bottom face (Y-)
    mesh.t8.v0 = makeMeshVertex(positions[0], float3(0.0, -1.0, 0.0), uvs[0], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0));
    mesh.t8.v1 = makeMeshVertex(positions[1], float3(0.0, -1.0, 0.0), uvs[1], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0));
    mesh.t8.v2 = makeMeshVertex(positions[5], float3(0.0, -1.0, 0.0), uvs[2], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0));

    mesh.t9.v0 = makeMeshVertex(positions[0], float3(0.0, -1.0, 0.0), uvs[0], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0));
    mesh.t9.v1 = makeMeshVertex(positions[5], float3(0.0, -1.0, 0.0), uvs[2], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0));
    mesh.t9.v2 = makeMeshVertex(positions[4], float3(0.0, -1.0, 0.0), uvs[3], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0));

    // Top face (Y+)
    mesh.t10.v0 = makeMeshVertex(positions[3], float3(0.0, 1.0, 0.0), uvs[0], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0));
    mesh.t10.v1 = makeMeshVertex(positions[7], float3(0.0, 1.0, 0.0), uvs[1], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0));
    mesh.t10.v2 = makeMeshVertex(positions[6], float3(0.0, 1.0, 0.0), uvs[2], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0));

    mesh.t11.v0 = makeMeshVertex(positions[3], float3(0.0, 1.0, 0.0), uvs[0], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0));
    mesh.t11.v1 = makeMeshVertex(positions[6], float3(0.0, 1.0, 0.0), uvs[2], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0));
    mesh.t11.v2 = makeMeshVertex(positions[2], float3(0.0, 1.0, 0.0), uvs[3], float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0));

    // Calculate bounds
    mesh.bounds_min = float3(-halfSize);
    mesh.bounds_max = float3(halfSize);
    mesh.center = float3(0.0);
    mesh.radius = length(float3(halfSize));

    // Calculate triangle normals and areas
    for (int i = 0; i < min(mesh.triangle_count, 12); i++) {
        Triangle3D tri = meshTriangleAt(mesh, i);
        float3 e1 = tri.v1.position - tri.v0.position;
        float3 e2 = tri.v2.position - tri.v0.position;
        tri.normal = normalize(cross(e1, e2));
        tri.area = length(cross(e1, e2)) * 0.5;
        meshSetTriangle(mesh, i, tri);
    }

    return mesh;
}

// Create a sphere mesh using the fixed octahedron approximation.
Mesh3D createSphereMesh(float radius, int subdivisions) {
    Mesh3D mesh;
    // The subdivisions argument is reserved; this helper returns eight faces.
    mesh.triangle_count = 8;

    float r = radius;
    float3 positions[6];
    positions[0] = float3(0.0, r, 0.0);
    positions[1] = float3(0.0, -r, 0.0);
    positions[2] = float3(-r, 0.0, 0.0);
    positions[3] = float3(r, 0.0, 0.0);
    positions[4] = float3(0.0, 0.0, r);
    positions[5] = float3(0.0, 0.0, -r);

    // Create 8 triangles for octahedron
    // Top pyramid
    mesh.t0 = makeMeshTriangle(
        makeMeshVertex(positions[0], normalize(positions[0]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[2], normalize(positions[2]), float2(0.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[4], normalize(positions[4]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0))
    );

    mesh.t1 = makeMeshTriangle(
        makeMeshVertex(positions[0], normalize(positions[0]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[4], normalize(positions[4]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[3], normalize(positions[3]), float2(1.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0))
    );

    mesh.t2 = makeMeshTriangle(
        makeMeshVertex(positions[0], normalize(positions[0]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[3], normalize(positions[3]), float2(1.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[5], normalize(positions[5]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0))
    );

    mesh.t3 = makeMeshTriangle(
        makeMeshVertex(positions[0], normalize(positions[0]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[5], normalize(positions[5]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0)),
        makeMeshVertex(positions[2], normalize(positions[2]), float2(0.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, 1.0), float4(1.0))
    );

    // Bottom pyramid
    mesh.t4 = makeMeshTriangle(
        makeMeshVertex(positions[1], normalize(positions[1]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[4], normalize(positions[4]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[2], normalize(positions[2]), float2(0.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0))
    );

    mesh.t5 = makeMeshTriangle(
        makeMeshVertex(positions[1], normalize(positions[1]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[3], normalize(positions[3]), float2(1.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[4], normalize(positions[4]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0))
    );

    mesh.t6 = makeMeshTriangle(
        makeMeshVertex(positions[1], normalize(positions[1]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[5], normalize(positions[5]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[3], normalize(positions[3]), float2(1.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0))
    );

    mesh.t7 = makeMeshTriangle(
        makeMeshVertex(positions[1], normalize(positions[1]), float2(0.5, 0.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[2], normalize(positions[2]), float2(0.0, 0.5), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0)),
        makeMeshVertex(positions[5], normalize(positions[5]), float2(0.5, 1.0), float3(1.0, 0.0, 0.0), float3(0.0, 0.0, -1.0), float4(1.0))
    );

    // Calculate bounds
    mesh.bounds_min = float3(-radius);
    mesh.bounds_max = float3(radius);
    mesh.center = float3(0.0);
    mesh.radius = radius;

    return mesh;
}

// === MESH TRANSFORMATIONS ===

// Transform mesh by matrix
Mesh3D transformMesh(Mesh3D mesh, float4x4 transform) {
    Mesh3D result = mesh;

    for (int i = 0; i < min(mesh.triangle_count, 12); i++) {
        Triangle3D tri = meshTriangleAt(mesh, i);
        tri.v0.position = mul(transform, float4(tri.v0.position, 1.0)).xyz;
        tri.v0.normal = normalize(mul(transform, float4(tri.v0.normal, 0.0)).xyz);
        tri.v1.position = mul(transform, float4(tri.v1.position, 1.0)).xyz;
        tri.v1.normal = normalize(mul(transform, float4(tri.v1.normal, 0.0)).xyz);
        tri.v2.position = mul(transform, float4(tri.v2.position, 1.0)).xyz;
        tri.v2.normal = normalize(mul(transform, float4(tri.v2.normal, 0.0)).xyz);
        meshSetTriangle(result, i, makeMeshTriangle(tri.v0, tri.v1, tri.v2));
    }

    // Update bounds (simplified)
    result.center = mul(transform, float4(mesh.center, 1.0)).xyz;

    return result;
}

// === RAY-TRIANGLE INTERSECTION ===

// Möller-Trumbore ray-triangle intersection
bool rayTriangleIntersect(float3 rayOrigin, float3 rayDir, Triangle3D triangle,
                         out float t, out float u, out float v, out float3 normal) {
    const float EPSILON = 0.0000001;

    float3 vertex0 = triangle.v0.position;
    float3 vertex1 = triangle.v1.position;
    float3 vertex2 = triangle.v2.position;

    float3 edge1 = vertex1 - vertex0;
    float3 edge2 = vertex2 - vertex0;

    float3 h = cross(rayDir, edge2);
    float a = dot(edge1, h);

    if (a > -EPSILON && a < EPSILON) return false;

    float f = 1.0 / a;
    float3 s = rayOrigin - vertex0;
    u = f * dot(s, h);

    if (u < 0.0 || u > 1.0) return false;

    float3 q = cross(s, edge1);
    v = f * dot(rayDir, q);

    if (v < 0.0 || u + v > 1.0) return false;

    t = f * dot(edge2, q);

    if (t > EPSILON) {
        normal = triangle.normal;
        return true;
    }

    return false;
}

// === MESH RAY CASTING ===

// Cast ray against mesh
bool rayMeshIntersect(float3 rayOrigin, float3 rayDir, Mesh3D mesh, out float hitT, out float3 hitNormal) {
    hitT = 1000000.0;
    bool hit = false;

    for (int i = 0; i < min(mesh.triangle_count, 12); i++) {
        float t, u, v;
        float3 normal;

        if (rayTriangleIntersect(rayOrigin, rayDir, meshTriangleAt(mesh, i), t, u, v, normal)) {
            if (t > 0.0 && t < hitT) {
                hitT = t;
                hitNormal = normal;
                hit = true;
            }
        }
    }

    return hit;
}

// === MESH RENDERING ===

// Render mesh with PBR shading
float3 renderMesh(Mesh3D mesh, float3 rayOrigin, float3 rayDir, float3 lightDir, float3 lightColor,
                 float3 albedo, float metallic, float roughness) {

    float hitT;
    float3 hitNormal;

    if (rayMeshIntersect(rayOrigin, rayDir, mesh, hitT, hitNormal)) {
        float3 hitPos = rayOrigin + rayDir * hitT;

        // PBR shading
        vec3 view_dir = -rayDir;

        // Half vector
        vec3 half_dir = normalize(view_dir + lightDir);

        // Dot products
        float NdotL = dotClamped(hitNormal, lightDir);
        float NdotV = dotClamped(hitNormal, view_dir);
        float NdotH = dotClamped(hitNormal, half_dir);
        float LdotH = dotClamped(lightDir, half_dir);

        // F0
        vec3 F0 = computeF0(albedo, metallic);

        // BRDF
        vec3 specular = CookTorrance(NdotH, NdotV, NdotL, LdotH, roughness, F0);
        vec3 diffuse = diffuseEnergyConservation(albedo, F0, metallic) / PI;

        vec3 color = (diffuse + specular) * lightColor * NdotL;

        // Add ambient
        color += albedo * 0.1;

        // Add rim lighting
        color += rimlight(hitNormal, view_dir, vec3(0.2), 2.0, 0.3);

        return color;
    }

    return float3(0.0); // No hit
}

// === INSTANCED RENDERING ===

// Render multiple mesh instances
float3 renderMeshInstances(MeshInstances3D instances, int instanceCount, Mesh3D baseMesh,
                          float3 rayOrigin, float3 rayDir, float3 lightDir, float3 lightColor) {

    float closestT = 1000000.0;
    MeshInstance3D closestInstance;
    float3 closestNormal = float3(0.0);

    // Find closest intersection
    for (int i = 0; i < min(instanceCount, 16); i++) {
        MeshInstance3D instance = meshInstanceAt(instances, i);
        if (!instance.visible) continue;

        // Invert the affine basis explicitly; inverse() is not portable OBS effect syntax.
        float4x4 transform = instance.transform;
        float3 origin = mul(transform, float4(0.0, 0.0, 0.0, 1.0)).xyz;
        float3 xAxis = mul(transform, float4(1.0, 0.0, 0.0, 0.0)).xyz;
        float3 yAxis = mul(transform, float4(0.0, 1.0, 0.0, 0.0)).xyz;
        float3 zAxis = mul(transform, float4(0.0, 0.0, 1.0, 0.0)).xyz;
        float3 invX = cross(yAxis, zAxis);
        float3 invY = cross(zAxis, xAxis);
        float3 invZ = cross(xAxis, yAxis);
        float det = dot(xAxis, invX);
        float volume = length(xAxis) * length(yAxis) * length(zAxis);
        if (volume == 0.0 || abs(det) <= 0.000001 * volume) continue;
        invX /= det;
        invY /= det;
        invZ /= det;
        float3 offset = rayOrigin - origin;
        float3 localRayOrigin = float3(dot(invX, offset), dot(invY, offset), dot(invZ, offset));
        // Do not normalize here: t must remain in the original ray's units.
        float3 localRayDir = float3(dot(invX, rayDir), dot(invY, rayDir), dot(invZ, rayDir));

        float hitT;
        float3 hitNormal;

        if (rayMeshIntersect(localRayOrigin, localRayDir, baseMesh, hitT, hitNormal)) {
            if (hitT > 0.0 && hitT < closestT) {
                closestT = hitT;
                closestInstance = instance;
                // Normals use the inverse transpose, including under nonuniform scale.
                closestNormal = normalize(invX * hitNormal.x + invY * hitNormal.y + invZ * hitNormal.z);
            }
        }
    }

    if (closestT < 1000000.0) {
        // PBR shading with instance material
        vec3 view_dir = -rayDir;
        vec3 half_dir = normalize(view_dir + lightDir);

        float NdotL = dotClamped(closestNormal, lightDir);
        float NdotV = dotClamped(closestNormal, view_dir);
        float NdotH = dotClamped(closestNormal, half_dir);
        float LdotH = dotClamped(lightDir, half_dir);

        vec3 F0 = computeF0(closestInstance.color, closestInstance.metallic);
        vec3 specular = CookTorrance(NdotH, NdotV, NdotL, LdotH, closestInstance.roughness, F0);
        vec3 diffuse = diffuseEnergyConservation(closestInstance.color, F0, closestInstance.metallic) / PI;

        vec3 color = (diffuse + specular) * lightColor * NdotL;
        color += closestInstance.color * 0.1; // Ambient
        color += rimlight(closestNormal, view_dir, vec3(0.2), 2.0, 0.3);

        return color;
    }

    return float3(0.0);
}

// === UTILITY FUNCTIONS ===

// Calculate mesh bounds
void calculateMeshBounds(inout Mesh3D mesh) {
    if (mesh.triangle_count == 0) return;

    mesh.bounds_min = float3(1000000.0);
    mesh.bounds_max = float3(-1000000.0);

    for (int i = 0; i < min(mesh.triangle_count, 12); i++) {
        Triangle3D tri = meshTriangleAt(mesh, i);
        mesh.bounds_min = min(mesh.bounds_min, min(tri.v0.position, min(tri.v1.position, tri.v2.position)));
        mesh.bounds_max = max(mesh.bounds_max, max(tri.v0.position, max(tri.v1.position, tri.v2.position)));
    }

    mesh.center = (mesh.bounds_min + mesh.bounds_max) * 0.5;
    mesh.radius = length(mesh.bounds_max - mesh.center);
}

// Check if ray intersects mesh bounding box (for optimization)
bool rayBoundsIntersect(float3 rayOrigin, float3 rayDir, float3 boundsMin, float3 boundsMax) {
    float3 invDir = 1.0 / rayDir;
    float3 tMin = (boundsMin - rayOrigin) * invDir;
    float3 tMax = (boundsMax - rayOrigin) * invDir;

    float3 t1 = min(tMin, tMax);
    float3 t2 = max(tMin, tMax);

    float tNear = max(max(t1.x, t1.y), t1.z);
    float tFar = min(min(t2.x, t2.y), t2.z);

    return tNear <= tFar && tFar >= 0.0;
}

#endif