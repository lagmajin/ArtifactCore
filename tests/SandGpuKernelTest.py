"""Compile the integer subset of SandGPUCompute's HLSL as C++ for headless checks.
Run with Python 3 and a C++17 compiler. Does not validate device bindings or DXIL.
"""
from pathlib import Path
import os
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "src/Graphics/SandGPUCompute.cpp").read_text(encoding="utf-8")
kernel = source.split("g_SimulateHLSL =", 1)[1].split(')#";', 1)[0]
kernel = kernel[kernel.index("#define M_EMPTY"):]
kernel = (kernel.replace("inout uint ", "uint& ")
          .replace("[numthreads(16, 16, 1)]", "")
          .replace("uint3 DTid : SV_DispatchThreadID", "int2 DTid")
          .replace("DTid.xy", "DTid"))
prefix = r"""
#include <algorithm>
#include <array>
#include <cassert>
#include <vector>
using uint = unsigned;
struct int2 {
    int x,y;
    int2(int a,int b): x(a),y(b) {}
    int2 operator+(int2 o) const { return {x+o.x,y+o.y}; }
    int2 operator-(int2 o) const { return {x-o.x,y-o.y}; }
    int2 operator*(int n) const { return {x*n,y*n}; }
};
int g_Width, g_Height;
uint g_Substep;
struct Image {
    std::vector<uint> data;
    uint& operator[](int2 p) {
        assert(p.x>=0 && p.x<g_Width && p.y>=0 && p.y<g_Height);
        return data.at(p.y*g_Width+p.x);
    }
} g_InputGrid;
struct Output : Image {
    uint& operator[](int2 p) {
        uint& cell = Image::operator[](p);
        assert(cell == 255); // one writer
        return cell;
    }
} g_OutputGrid;
"""
checks = r"""
int main() {
    for (int h : {1,2,3,16,17,32,33,48})
    for (int w : {1,2,5,15,16,31,32,33,64}) {
        g_Width=w; g_Height=h;
        auto& a=g_InputGrid.data;
        auto& b=g_OutputGrid.data;
        a.resize(w*h);
        for (int i=0;i<w*h;++i) a[i]=hash3(i,w,h)%4;
        auto initial=a;
        for (g_Substep=0;g_Substep<128;++g_Substep) {
            b.assign(w*h,255);
            for(int y=0;y<(h/2+16)/16*16;++y)
                for(int x=0;x<(w/2+16)/16*16;++x)
                    SimulateMain({x,y});
            for(uint m=0;m<4;++m)
                assert(std::count(b.begin(),b.end(),m)==std::count(initial.begin(),initial.end(),m));
            for(int i=0;i<w*h;++i)
                if(initial[i]==M_STONE) assert(b[i]==M_STONE);
            a.swap(b);
        }
    }
    uint a=M_SAND,b=M_STONE,c=M_WATER,d=M_STONE;
    evolve(a,b,c,d,0);
    assert(c==M_SAND && a==M_WATER);
    assert(react(M_WOOD,M_FIRE,0,0,0)==M_FIRE);
    assert(react(M_WOOD,M_ACID,0,0,0)==M_EMPTY);
}
"""
with tempfile.TemporaryDirectory() as temp:
    path = Path(temp) / "check.cpp"
    path.write_text(prefix + kernel + checks, encoding="utf-8")
    exe = path.with_suffix(".exe")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-O2", str(path), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
