// harness <dir> <prefix> ox oy rot : reads raw.bin corr.bin pat.bin (+nrm.bin) + params, writes albedo.bin (+normal.bin)
#include "cs2_glove_bake.hpp"
#include <cstdio>
#include <string>
using namespace Cs2Glove;
static std::vector<std::uint8_t> load(const std::string& p) {
    std::vector<std::uint8_t> d; FILE* f = std::fopen(p.c_str(), "rb"); if (!f) return d;
    std::fseek(f, 0, SEEK_END); d.resize(std::ftell(f)); std::fseek(f, 0, SEEK_SET); std::fread(d.data(), 1, d.size(), f); std::fclose(f); return d; }
int main(int argc, char** argv) {
    std::string dir = argv[1];
    Params_t p; int paint, respects;
    FILE* f = std::fopen(argv[2], "r");
    std::fscanf(f, "%lf %lf %lf %lf %d %d %lf", &p.sx, &p.sy, &p.cx, &p.cy, &paint, &respects, &p.emboss);
    p.paint = paint; p.respects = respects;
    for (int i = 0; i < 8; ++i) { int fl; std::fscanf(f, "%lf %lf %lf %lf %d", &p.color[i][0], &p.color[i][1], &p.color[i][2], &p.color[i][3], &fl); p.pattern[i] = fl; }
    std::fclose(f);
    auto raw = load(dir + "/raw.bin"), corr = load(dir + "/corr.bin"), pat = load(dir + "/pat.bin"), nrm = load(dir + "/nrm.bin");
    unsigned dims[3]; FILE* g = std::fopen((dir + "/dims.txt").c_str(), "r"); std::fscanf(g, "%u %u %u", &dims[0], &dims[1], &dims[2]); std::fclose(g);
    Inputs_t in; in.size = dims[0]; in.patternW = dims[1]; in.patternH = dims[2];
    in.raw = raw.data(); in.corr = corr.data(); in.pattern = pat.data(); in.normal = nrm.empty() ? nullptr : nrm.data();
    std::vector<std::uint8_t> a, n;
    Bake(in, p, std::atof(argv[3]), std::atof(argv[4]), std::atof(argv[5]), a, n);
    FILE* o = std::fopen((dir + "/albedo.bin").c_str(), "wb"); std::fwrite(a.data(), 1, a.size(), o); std::fclose(o);
    if (!n.empty()) { o = std::fopen((dir + "/normal.bin").c_str(), "wb"); std::fwrite(n.data(), 1, n.size(), o); std::fclose(o); }
}
