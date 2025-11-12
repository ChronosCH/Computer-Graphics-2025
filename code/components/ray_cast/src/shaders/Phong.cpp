// Phong材质着色器实现
// 实现了Phong光照模型的着色计算
#include "shaders/Phong.hpp"

#include <algorithm>
#include <glm/gtx/norm.hpp>

namespace RayCast
{
    namespace
    {
        float convertRoughnessToShininess(float roughness) {
            float r = std::clamp(roughness, 0.02f, 1.0f);
            float smoothness = 1.0f - r;
            float shininess = smoothness * smoothness * 196.0f + 4.0f;
            return std::max(4.0f, shininess);
        }

        float computeF0(float n, float k) {
            float numerator = (n - 1.0f) * (n - 1.0f) + k * k;
            float denominator = (n + 1.0f) * (n + 1.0f) + k * k;
            if (denominator <= 0.0f) return 0.0f;
            return numerator / denominator;
        }
    }

    // 构造函数
    // material: 材质参数
    // textures: 纹理数组
    Phong::Phong(Material& material, vector<Texture>& textures)
        : Shader(material, textures)
    {
        using PW = Property::Wrapper;

        diffuseColor = {1.0f, 1.0f, 1.0f};
        if (auto opt = material.getProperty<PW::RGBType>("diffuseColor")) {
            diffuseColor = opt->value;
        }

        bool hasSpecularColor = false;
        specularColor = {1.0f, 1.0f, 1.0f};
        if (auto opt = material.getProperty<PW::RGBType>("specularColor")) {
            specularColor = opt->value;
            hasSpecularColor = true;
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

        shininess = convertRoughnessToShininess(roughness);
        if (auto opt = material.getProperty<PW::FloatType>("specularEx")) {
            shininess = std::max(1.0f, opt->value);
        }

        if (!hasSpecularColor) {
            specularColor = {
                computeF0(ior.r, absorption.r),
                computeF0(ior.g, absorption.g),
                computeF0(ior.b, absorption.b)
            };
        }
    }

    // 计算着色结果
    // in: 视线方向
    // out: 光源方向
    // hit: 相交记录
    // 返回着色计算的颜色值
    RGB Phong::shade(const Vec3& in, const Vec3& out, const HitRecordBase& hit) const {
        Vec3 N = glm::normalize(hit.normal);
        Vec3 L = glm::normalize(out);
        Vec3 V = glm::normalize(in);

        float NdotL = std::max(glm::dot(N, L), 0.0f);
        float NdotV = std::max(glm::dot(N, V), 0.0f);
        if (NdotL <= 0.0f || NdotV <= 0.0f) {
            return Vec3{0.0f};
        }

        Vec3 diffuse = diffuseColor * NdotL;
        Vec3 specular{0.0f};

        Vec3 H = L + V;
        float hLenSq = glm::length2(H);
        if (hLenSq > 0.0f) {
            H /= glm::sqrt(hLenSq);
            float NdotH = std::max(glm::dot(N, H), 0.0f);
            float VdotH = std::max(glm::dot(V, H), 0.0f);
            float specWeight = glm::pow(NdotH, shininess);
            Vec3 fresnel = specularColor + (Vec3{1.0f} - specularColor) * glm::pow(1.0f - VdotH, 5.0f);
            specular = fresnel * specWeight;
        }

        return clamp(diffuse + specular);
    }
}