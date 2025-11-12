// 光线投射渲染器实现
// 实现了基本的光线投射渲染算法，包括阴影计算
#include "RayCastRenderer.hpp"
#include "VertexTransformer.hpp"
#include "intersections/intersections.hpp"

#include <algorithm>
#include <array>
#include <glm/gtx/norm.hpp>

namespace
{
    using NRenderer::Vec3;
    using NRenderer::RGB;

    constexpr std::array<Vec3, 6> OCTAHEDRON_DIRECTIONS = {
        Vec3{0.0f, 1.0f, 0.0f},
        Vec3{0.0f, -1.0f, 0.0f},
        Vec3{1.0f, 0.0f, 0.0f},
        Vec3{-1.0f, 0.0f, 0.0f},
        Vec3{0.0f, 0.0f, 1.0f},
        Vec3{0.0f, 0.0f, -1.0f}
    };

    constexpr std::array<std::array<int, 3>, 8> OCTAHEDRON_FACES = {
        std::array<int, 3>{0, 4, 2}, // top +X +Z
        std::array<int, 3>{0, 2, 5}, // top +X -Z
        std::array<int, 3>{0, 5, 3}, // top -X -Z
        std::array<int, 3>{0, 3, 4}, // top -X +Z
        std::array<int, 3>{1, 2, 4}, // bottom +X +Z
        std::array<int, 3>{1, 5, 2}, // bottom +X -Z
        std::array<int, 3>{1, 3, 5}, // bottom -X -Z
        std::array<int, 3>{1, 4, 3}  // bottom -X +Z
    };

    inline Vec3 computeBarycentric(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c) {
        Vec3 v0 = b - a;
        Vec3 v1 = c - a;
        Vec3 v2 = p - a;

        float d00 = glm::dot(v0, v0);
        float d01 = glm::dot(v0, v1);
        float d11 = glm::dot(v1, v1);
        float d20 = glm::dot(v2, v0);
        float d21 = glm::dot(v2, v1);
        float denom = d00 * d11 - d01 * d01;

        if (glm::abs(denom) < 1e-6f) {
            return Vec3{1.0f, 0.0f, 0.0f};
        }

        float v = (d11 * d20 - d01 * d21) / denom;
        float w = (d00 * d21 - d01 * d20) / denom;
        float u = 1.0f - v - w;
        return Vec3{u, v, w};
    }

    inline size_t selectOctaPatch(const Vec3& dir) {
        bool top = dir.y >= 0.0f;
        bool posX = dir.x >= 0.0f;
        bool posZ = dir.z >= 0.0f;

        if (top) {
            if (posX) {
                return posZ ? 0u : 1u;
            }
            return posZ ? 3u : 2u;
        }

        if (posX) {
            return posZ ? 4u : 5u;
        }
        return posZ ? 7u : 6u;
    }
}

namespace RayCast
{
    // 释放渲染结果
    // r: 渲染结果
    void RayCastRenderer::release(const RenderResult& r) {
        auto [p, w, h] = r;
        delete[] p;
    }

    // 伽马校正
    // rgb: 输入的RGB颜色
    // 返回校正后的颜色
    RGB RayCastRenderer::gamma(const RGB& rgb) {
        return glm::sqrt(rgb);
    }

    // 渲染场景
    // 返回渲染结果
    auto RayCastRenderer::render() -> RenderResult {
        auto width = scene.renderOption.width;
        auto height = scene.renderOption.height;
        // 创建像素缓冲区
        auto pixels = new RGBA[width*height];

        // 执行顶点变换
        VertexTransformer vertexTransformer{};
        vertexTransformer.exec(spScene);

        // 预计算Gouraud顶点颜色
        precomputeGouraudColors();

        // 创建着色器程序
        ShaderCreator shaderCreator{};
        shaderPrograms.clear();
        for (auto& mtl : scene.materials) {
            shaderPrograms.push_back(shaderCreator.create(mtl, scene.textures));
        }

        // 对每个像素进行光线追踪
        for (int i=0; i<height; i++) {
            for (int j=0; j < width; j++) {
                // 生成光线
                auto ray = camera.shoot(float(j)/float(width), float(i)/float(height));
                // 追踪光线获取颜色
                auto color = trace(ray);
                // 颜色后处理
                color = clamp(color);
                color = gamma(color);
                pixels[(height-i-1)*width+j] = {color, 1};
            }
        }

        return {pixels, width, height};
    }
    
    // 光线追踪
    // r: 输入光线
    // 返回该光线对应的颜色
    RGB RayCastRenderer::trace(const Ray& r) {
        auto hitOpt = closestHit(r);
        if (!hitOpt) {
            return Vec3{0.0f};
        }

        auto& hitRec = *hitOpt;
        Vec3 ambientTerm = scene.ambient.constant;

        Material* materialPtr = nullptr;
        if (hitRec.material.valid()) {
            auto materialIndex = hitRec.material.index();
            if (materialIndex < scene.materials.size()) {
                materialPtr = &scene.materials[materialIndex];
                using PW = Property::Wrapper;
                Vec3 diffuse{1.0f, 1.0f, 1.0f};
                if (auto opt = materialPtr->getProperty<PW::RGBType>("diffuseColor")) {
                    diffuse = opt->value;
                } else if (auto optBase = materialPtr->getProperty<PW::RGBType>("baseColor")) {
                    diffuse = optBase->value;
                }
                ambientTerm = diffuse * scene.ambient.constant;
            }
        }

        if (scene.pointLightBuffer.empty()) {
            return clamp(ambientTerm);
        }

        auto& light = scene.pointLightBuffer[0];
        Vec3 lightDir = glm::normalize(light.position - hitRec.hitPoint);

        if (glm::dot(lightDir, hitRec.normal) <= 0.0f) {
            return clamp(ambientTerm);
        }

        float distance = glm::length(light.position - hitRec.hitPoint);
        Ray shadowRay{hitRec.hitPoint, lightDir};
        auto shadowHit = closestHit(shadowRay);

        Vec3 color = ambientTerm;

        bool occluded = shadowHit && shadowHit->t <= distance;
        if (!occluded && materialPtr) {
            auto materialIndex = hitRec.material.index();
            if (materialIndex < shaderPrograms.size()) {
                auto shading = shaderPrograms[materialIndex]->shade(-r.direction, lightDir, hitRec);
                color += shading * light.intensity;
            }
        }

        return clamp(color);
    }

    // 计算最近的相交物体
    // r: 输入光线
    // 返回最近的相交记录
    HitRecord RayCastRenderer::closestHit(const Ray& r) {
        HitRecord closestHit = nullopt;
        float closest = FLOAT_INF;
        // 检查与球体的相交
        for (size_t i = 0; i < scene.sphereBuffer.size(); ++i) {
            auto& s = scene.sphereBuffer[i];
            auto hitRecord = Intersection::xSphere(r, s, 0.01f, closest);
            if (hitRecord && hitRecord->t < closest) {
                if (i < sphereGouraudData.size() && sphereGouraudData[i].enabled) {
                    attachGouraudSphereData(i, *hitRecord, s);
                }
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        // 检查与三角形的相交
        for (auto& t : scene.triangleBuffer) {
            auto hitRecord = Intersection::xTriangle(r, t, 0.01, closest);
            if (hitRecord && hitRecord->t < closest) {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        // 检查与平面的相交
        for (auto& p : scene.planeBuffer) {
            auto hitRecord = Intersection::xPlane(r, p, 0.01, closest);
            if (hitRecord && hitRecord->t < closest) {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        return closestHit; 
    }

    float RayCastRenderer::convertRoughnessToShininess(float roughness) const {
        auto r = std::clamp(roughness, 0.02f, 1.0f);
        auto smoothness = 1.0f - r;
        // 平滑值越大，镜面越锐利
        float shininess = smoothness * smoothness * 196.0f + 4.0f;
        return std::max(4.0f, shininess);
    }

    RGB RayCastRenderer::evaluateVertexPhong(const Vec3& position,
                                             const Vec3& normal,
                                             Material& material,
                                             const PointLight& light,
                                             const Vec3& cameraPosition) const {
        using PW = Property::Wrapper;

        Vec3 diffuseColor{1.0f, 1.0f, 1.0f};
        if (auto opt = material.getProperty<PW::RGBType>("diffuseColor")) {
            diffuseColor = opt->value;
        }

        Vec3 specularColor{1.0f, 1.0f, 1.0f};
        bool hasSpecColor = false;
        if (auto opt = material.getProperty<PW::RGBType>("specularColor")) {
            specularColor = opt->value;
            hasSpecColor = true;
        }

        Vec3 ior{1.5f, 1.5f, 1.5f};
        if (auto opt = material.getProperty<PW::Vec3Type>("ior")) {
            ior = opt->value;
        }

        Vec3 absorption{0.0f, 0.0f, 0.0f};
        if (auto opt = material.getProperty<PW::Vec3Type>("absorption")) {
            absorption = opt->value;
        }

        float roughness = 0.4f;
        if (auto opt = material.getProperty<PW::FloatType>("roughness")) {
            roughness = std::clamp(opt->value, 0.0f, 1.0f);
        }

        float shininess = convertRoughnessToShininess(roughness);
        if (auto opt = material.getProperty<PW::FloatType>("specularEx")) {
            shininess = std::max(1.0f, opt->value);
        }

        if (!hasSpecColor) {
            auto computeF0 = [](float n, float k) -> float {
                float numerator = (n - 1.0f) * (n - 1.0f) + k * k;
                float denominator = (n + 1.0f) * (n + 1.0f) + k * k;
                if (denominator <= 0.0f) return 0.0f;
                return numerator / denominator;
            };
            specularColor = {
                computeF0(ior.r, absorption.r),
                computeF0(ior.g, absorption.g),
                computeF0(ior.b, absorption.b)
            };
        }

    // 漫反射直接使用基色，吸收主要体现在菲涅耳系数中
        Vec3 diffuseTerm = diffuseColor;

        Vec3 N = glm::normalize(normal);
        Vec3 L = glm::normalize(light.position - position);
        Vec3 V = glm::normalize(cameraPosition - position);

        float NdotL = std::max(glm::dot(N, L), 0.0f);
        float NdotV = std::max(glm::dot(N, V), 0.0f);
        if (NdotL <= 0.0f || NdotV <= 0.0f) {
            return Vec3{0.0f};
        }

        Vec3 diffuseContrib = diffuseTerm * NdotL;
        Vec3 specularContrib{0.0f};

        Vec3 H = L + V;
        float hLenSq = glm::length2(H);
        if (hLenSq > 0.0f) {
            H /= glm::sqrt(hLenSq);
            float NdotH = std::max(glm::dot(N, H), 0.0f);
            float VdotH = std::max(glm::dot(V, H), 0.0f);
            float specWeight = glm::pow(NdotH, shininess);
            Vec3 fresnel = specularColor + (Vec3{1.0f} - specularColor) * glm::pow(1.0f - VdotH, 5.0f);
            specularContrib = fresnel * specWeight;
        }

        return clamp(diffuseContrib + specularContrib);
    }

    void RayCastRenderer::precomputeGouraudColors() {
        sphereGouraudData.assign(scene.sphereBuffer.size(), GouraudSphereData{});

        if (scene.pointLightBuffer.empty()) {
            return;
        }

        const auto& light = scene.pointLightBuffer[0];
        const Vec3 cameraPos = camera.getPosition();

        for (auto& triangle : scene.triangleBuffer) {
            if (!triangle.material.valid()) continue;
            auto materialIndex = triangle.material.index();
            if (materialIndex >= scene.materials.size()) continue;

            auto& material = scene.materials[materialIndex];
            if (material.type != 2) continue;

            Vec3 normal = triangle.normal;
            if (glm::length2(normal) < 0.0001f) {
                normal = glm::normalize(glm::cross(triangle.v2 - triangle.v1, triangle.v3 - triangle.v1));
            } else {
                normal = glm::normalize(normal);
            }

            triangle.v1Color = evaluateVertexPhong(triangle.v1, normal, material, light, cameraPos);
            triangle.v2Color = evaluateVertexPhong(triangle.v2, normal, material, light, cameraPos);
            triangle.v3Color = evaluateVertexPhong(triangle.v3, normal, material, light, cameraPos);
        }

        for (size_t sphereIndex = 0; sphereIndex < scene.sphereBuffer.size(); ++sphereIndex) {
            auto& sphere = scene.sphereBuffer[sphereIndex];
            if (!sphere.material.valid()) continue;

            auto materialIndex = sphere.material.index();
            if (materialIndex >= scene.materials.size()) continue;

            auto& material = scene.materials[materialIndex];
            if (material.type != 2) continue;

            computeGouraudSphere(sphereIndex, material, light, cameraPos);
        }
    }

    void RayCastRenderer::computeGouraudSphere(size_t sphereIndex,
                                               Material& material,
                                               const PointLight& light,
                                               const Vec3& cameraPosition) {
        if (sphereIndex >= sphereGouraudData.size()) return;
        auto& data = sphereGouraudData[sphereIndex];
        data = GouraudSphereData{};
        data.enabled = true;

        const auto& sphere = scene.sphereBuffer[sphereIndex];
        Vec3 center = sphere.position;
        float radius = sphere.radius;

        for (size_t face = 0; face < OCTAHEDRON_FACES.size(); ++face) {
            auto& tri = data.patches[face];
            const auto& indices = OCTAHEDRON_FACES[face];

            Vec3 positions[3];
            Vec3 normals[3];
            RGB colors[3];

            for (int corner = 0; corner < 3; ++corner) {
                const Vec3 dir = glm::normalize(OCTAHEDRON_DIRECTIONS[indices[corner]]);
                normals[corner] = dir;
                positions[corner] = center + radius * dir;
                colors[corner] = evaluateVertexPhong(positions[corner], dir, material, light, cameraPosition);
            }

            tri.v1 = positions[0];
            tri.v2 = positions[1];
            tri.v3 = positions[2];
            tri.v1Color = colors[0];
            tri.v2Color = colors[1];
            tri.v3Color = colors[2];
            tri.normal = glm::normalize(glm::cross(tri.v2 - tri.v1, tri.v3 - tri.v1));
            tri.material = sphere.material;
        }
    }

    void RayCastRenderer::attachGouraudSphereData(size_t sphereIndex,
                                                  HitRecordBase& hitRecord,
                                                  const Sphere& sphere) const {
        if (sphereIndex >= sphereGouraudData.size()) return;
        const auto& data = sphereGouraudData[sphereIndex];
        if (!data.enabled) return;

        Vec3 normal = glm::normalize(hitRecord.hitPoint - sphere.position);
        size_t patchIndex = selectOctaPatch(normal);
        patchIndex = std::min<size_t>(patchIndex, data.patches.size() - 1);

        const auto& tri = data.patches[patchIndex];
        Vec3 bary = computeBarycentric(hitRecord.hitPoint, tri.v1, tri.v2, tri.v3);

        if (bary.x < 0.0f || bary.y < 0.0f || bary.z < 0.0f) {
            bary = Vec3{std::max(bary.x, 0.0f), std::max(bary.y, 0.0f), std::max(bary.z, 0.0f)};
        }
        float sum = bary.x + bary.y + bary.z;
        if (sum > 0.0f) {
            bary /= sum;
        } else {
            bary = Vec3{1.0f, 0.0f, 0.0f};
        }

        hitRecord.barycentricCoords = bary;
        hitRecord.triangle = &tri;
    }
}