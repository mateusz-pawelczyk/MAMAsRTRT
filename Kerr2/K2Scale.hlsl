// Nearest-neighbour display copy, including D3D12 buffer row alignment.
cbuffer Size : register(b0) { uint width, height, outWidth, outHeight, stride; };
RWStructuredBuffer<uint> pixels : register(u1);
RWStructuredBuffer<uint> scaled : register(u3);
[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= outWidth || id.y >= outHeight) return;
    uint2 xy = ((2 * id.xy + 1) * uint2(width, height)) / (2 * uint2(outWidth, outHeight));
    scaled[id.y * stride + id.x] = pixels[xy.y * width + xy.x];
}
