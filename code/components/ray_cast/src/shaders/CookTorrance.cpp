#include "shaders/CookTorrance.hpp"

namespace RayCast
{
    CookTorrance::CookTorrance(Material& material, vector<Texture>& textures)
        : Shader(material, textures)
    {
        // 获取材质属性
        using PW = Property::Wrapper;
        
        // 读取基础颜色（默认白色）
        auto optBaseColor = material.getProperty<PW::RGBType>("baseColor");
        if (optBaseColor) baseColor = (*optBaseColor).value;
        else baseColor = {1, 1, 1};
        
        // 读取粗糙度（默认 0.5 中等粗糙）
        auto optRoughness = material.getProperty<PW::FloatType>("roughness");
        // 使用clamp函数将粗糙度限制在[0.01, 1.0]之间
        if (optRoughness) roughness = clamp(optRoughness->value, 1.0f, 0.01f);
        else roughness = 0.5f;
        
        // 读取金属度（默认 1.0 纯金属）
        auto optMetallic = material.getProperty<PW::FloatType>("metallic");
        // 使用clamp函数将金属度限制在[0.0, 1.0]之间
        if (optMetallic) metalness = clamp(optMetallic->value, 1.0f, 0.0f);
        else metalness = 1.0f;
        
        // 计算 F0（基础反射率）
        // 电介质（塑料/玻璃）：F0 = {0.04, 0.04, 0.04}（灰色）
        // 金属：F0 = baseColor（有色反射）
        RGB dielectricF0 = {0.04f, 0.04f, 0.04f};
        F0 = glm::mix(dielectricF0, baseColor, metalness);

        // 添加调试输出查看材质参数
        std::cout << "CookTorrance: roughness=" << roughness 
          << " metalness=" << metalness 
          << " baseColor=" << baseColor << std::endl;
    }
    
    // ============ D 项：GGX 微表面分布 ============
    float CookTorrance::D_GGX(const Vec3& N, const Vec3& H, float alpha) const 
    {
        // 计算法线与半程向量的点积
        float NdotH = glm::max(glm::dot(N, H), 0.0f);
        // 计算alpha的平方
        float alpha2 = alpha * alpha;
        // 计算分母
        float denom = NdotH * NdotH * (alpha2 - 1.0f) + 1.0f;
        // 计算分母的平方
        denom = PI * denom * denom;
        // 返回法线分布函数
        
        return alpha2 / denom;
    }
    
    // ============ F 项：Schlick 菲涅尔近似 ============
    RGB CookTorrance::F_Schlick(const Vec3& V, const Vec3& H, const RGB& F0) const 
    {
        // 计算入射方向与半程向量的点积
        float VdotH = glm::max(glm::dot(V, H), 0.0f);
        // 计算term
        float term = glm::pow(1.0f - VdotH, 5.0f);
        // 返回菲涅尔反射函数
        
        return F0 + (1.0f - F0) * term;
    }
    
    // ============ G1 辅助函数：单向几何遮蔽 ============
    float CookTorrance::G1_GGX(const Vec3& N, const Vec3& X, float alpha) const 
    {
        // 计算法线与方向X的点积
        float NdotX = glm::max(glm::dot(N, X), 0.0f);

        // 添加除0保护
        if (NdotX <= 0.0001f) return 0.0f;  

        float alpha2 = alpha * alpha;
     
        float tanTheta2 = (1.0f - NdotX * NdotX) / (NdotX * NdotX);
        return 2.0f / (1.0f + glm::sqrt(1.0f + alpha2 * tanTheta2));
    }
    
    // ============ G 项：Smith 双向遮蔽 ============
    float CookTorrance::G_Smith(const Vec3& N, const Vec3& L, const Vec3& V, float alpha) const 
    {
        // 计算单向几何遮蔽
        float G_L = G1_GGX(N, L, alpha);
        // 计算单向几何遮蔽
        float G_V = G1_GGX(N, V, alpha);
        
        // 返回双向几何遮蔽
        return G_L * G_V;
    }
    
    // ============ 主着色函数 ============
    RGB CookTorrance::shade(const Vec3& in, const Vec3& out, const HitRecordBase& hit) const 
    {
        auto normal = hit.normal;
        // 归一化法线
        Vec3 N = glm::normalize(normal);
        // 归一化光源方向
    Vec3 L = glm::normalize(out);      // 指向光源
    Vec3 V = glm::normalize(in);       // 指向相机（trace中已经传入由表面指向相机的向量）
        Vec3 H = glm::normalize(L + V);    // 半程向量
        
        // 计算法线与光源方向的点积
        float NdotL = glm::max(glm::dot(N, L), 0.0f);
        float NdotV = glm::max(glm::dot(N, V), 0.0f);
        
        // 提前退出：光源在背面
        if (NdotL <= 0.0f || NdotV <= 0.0f) {
            return {0, 0, 0};
        }
        
        // ============ 计算 BRDF 三项 ============
        float alpha = roughness * roughness;  // α = roughness²
        float D = D_GGX(N, H, alpha);
        RGB F = F_Schlick(V, H, F0);
        float G = G_Smith(N, L, V, alpha);
        
        // ============ Cook-Torrance 镜面反射项 ============
        float denom = 4.0f * NdotL * NdotV + 0.0001f;  // 防除零
        RGB specular = (D * F * G) / denom;
        
        // ============ 漫反射项（仅非金属部分）============
        RGB kD = (RGB(1.0f) - F) * (1.0f - metalness);  // 能量守恒
        RGB diffuse = kD * baseColor / PI;
        
        // ============ 最终合成 ============
        RGB result = (diffuse + specular) * NdotL;

        return result;
    }
}