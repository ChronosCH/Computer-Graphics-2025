#pragma once
#ifndef __GOURAUD_PHONG_HPP__
#define __GOURAUD_PHONG_HPP__

#include "Shader.hpp"

namespace RayCast
{
    // Gouraud-Phong 着色器
    // 在三角形顶点执行Phong光照，并在片元阶段进行插值
    class GouraudPhong : public Shader
    {
    private:
        Vec3 diffuseColor;      // 漫反射颜色
        Vec3 specularColor;     // 镜面反射颜色（备用）
        float specularExponent; // 镜面反射指数

    public:
        GouraudPhong(Material& material, vector<Texture>& textures);

        // Gouraud着色：若存在三角形重心坐标则进行顶点插值
        RGB shade(const Vec3& in, const Vec3& out, const HitRecordBase& hit) const override;
    };
}

#endif
