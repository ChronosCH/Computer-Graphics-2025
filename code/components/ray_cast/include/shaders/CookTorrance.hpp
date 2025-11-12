#pragma once
#ifndef __COOK_TORRANCE_HPP__
#define __COOK_TORRANCE_HPP__

#include "Shader.hpp"

namespace RayCast
{
    class CookTorrance : public Shader
    {
    private:
        RGB baseColor; //基础颜色（金属会影响F0）
        float roughness; //粗糙度（0.01-1.0）
        float metalness; //金属度（0.0-1.0）(1=纯金属，0=电介质)
        RGB F0; //基础反射率（从 IOR 或者 metalness 计算）

        // ======= 私有辅助函数（BRDF 组件） =======
        // 法线分布函数（GGX）
        float D_GGX(const Vec3& normal, const Vec3& halfway, float alpha) const;
        // 菲涅尔反射函数（Schlick）
        RGB F_Schlick(const Vec3& V, const Vec3& H, const RGB& F0) const;
        // 几何函数（Smith）
        float G_Smith(const Vec3& N, const Vec3& L, const Vec3& V, float alpha) const;
        // 几何函数（GGX）
        float G1_GGX(const Vec3& N, const Vec3& X, float alpha) const;

    public:
        // 构造函数
        // material: 材质参数
        // textures: 纹理数组
        CookTorrance(Material& material, vector<Texture>& textures);
        // 重写着色函数
        // in: 入射方向
        // out: 出射方向
        // normal: 表面法线
        // 返回着色计算的颜色值
        virtual RGB shade(const Vec3& in, const Vec3& out, const HitRecordBase& hit) const override;
    };
}

#endif