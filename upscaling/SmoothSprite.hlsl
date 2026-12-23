sampler2D image : register(s0);
float4 limits : register(c0);
float4 main(float2 uv : TEXCOORD0, float4 color : COLOR0) : COLOR0 {
    return tex2D(image, clamp(uv, limits.xy, limits.zw)) * color;
}
