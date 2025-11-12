#include "shaders/GouraudPhong.hpp"

#include "scene/Model.hpp"

#include <algorithm>

namespace RayCast
{
    namespace
    {
        inline RGB fallbackPhong(const Vec3& in,
                                 const Vec3& out,
                                 const Vec3& normal,
                                 const Vec3& diffuseColor,
                                 const Vec3& specularColor,
                                 float specularExponent) {
            Vec3 v = glm::normalize(in);
            Vec3 n = glm::normalize(normal);
            Vec3 l = glm::normalize(out);

            float NdotL = std::max(glm::dot(n, l), 0.0f);
            float NdotV = std::max(glm::dot(n, v), 0.0f);
            if (NdotL <= 0.0f || NdotV <= 0.0f) {
                return Vec3{0.0f};
            }

            Vec3 diffuse = diffuseColor * NdotL;

            Vec3 r = glm::reflect(-l, n);
            float specularWeight = glm::pow(std::max(glm::dot(r, v), 0.0f), specularExponent);
            Vec3 specular = specularColor * specularWeight;

            return clamp(diffuse + specular);
        }
    }

    GouraudPhong::GouraudPhong(Material& material, vector<Texture>& textures)
        : Shader(material, textures)
    {
        using PW = Property::Wrapper;
        diffuseColor = {1.0f, 1.0f, 1.0f};
        if (auto opt = material.getProperty<PW::RGBType>("diffuseColor")) {
            diffuseColor = opt->value;
        }

        specularColor = {1.0f, 1.0f, 1.0f};
        if (auto opt = material.getProperty<PW::RGBType>("specularColor")) {
            specularColor = opt->value;
        }
        else if (auto opt = material.getProperty<PW::RGBType>("baseColor")) {
            specularColor = opt->value;
        }

        specularExponent = 32.0f;
        if (auto opt = material.getProperty<PW::FloatType>("specularEx")) {
            specularExponent = std::max(1.0f, opt->value);
        }
        else if (auto opt = material.getProperty<PW::FloatType>("roughness")) {
            float roughness = std::clamp(opt->value, 0.02f, 1.0f);
            float smoothness = 1.0f - roughness;
            specularExponent = std::max(1.0f, smoothness * smoothness * 1024.0f + 2.0f);
        }
    }

    RGB GouraudPhong::shade(const Vec3& in, const Vec3& out, const HitRecordBase& hit) const {
        if (hit.triangle) {
            const auto& tri = *hit.triangle;
            Vec3 bary = hit.barycentricCoords;
            // 保障数值稳定：若重心和略偏离1则归一化
            float barySum = bary.x + bary.y + bary.z;
            if (barySum > 0.0001f) {
                bary /= barySum;
            }
            RGB color = tri.v1Color * bary.x + tri.v2Color * bary.y + tri.v3Color * bary.z;
            return clamp(color);
        }
        // 非三角形几何体退化为普通Phong
        return fallbackPhong(in, out, hit.normal, diffuseColor, specularColor, specularExponent);
    }
}
