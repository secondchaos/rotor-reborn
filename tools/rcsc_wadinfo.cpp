// rcsc-wadinfo: developer tool that prints the contents of a WAD file.
//   rcsc-wadinfo <file.wad> [--objects] [--meshes]
#include <cstdio>
#include <string>

#include "assets/level_data.hpp"
#include "assets/wad_file.hpp"

using namespace rcsc;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: rcsc-wadinfo <file.wad> [--objects] [--meshes]\n");
        return 2;
    }
    bool showObjects = false, showMeshes = false;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        showObjects |= a == "--objects";
        showMeshes |= a == "--meshes";
    }
    try {
        WadFile wad = WadFile::load(argv[1]);
        for (const auto& r : wad.records()) {
            if (r.is(WadRecordType::Variable))
                std::printf("var  %-28s = %d\n", r.name.c_str(), static_cast<int>(readU32(r.info, 0)));
            else
                std::printf("rec  %-28s type %5u  %7zu bytes @%#zx\n", r.name.c_str(), r.type, r.body.size(), r.fileOffset);
        }
        LevelData level = decodeLevel(wad);
        if (showObjects)
            for (const auto& o : level.objects)
                std::printf("obj  %-16s pos(%7.0f %6.0f %7.0f) rot(%5.0f %5.0f %5.0f) scale(%.2f %.2f %.2f) %-16s p=[%d %d %d %d %d %d %d]\n",
                            o.entityName.c_str(), o.position.x, o.position.y, o.position.z,
                            radiansToPsxAngle(o.rotation.x), radiansToPsxAngle(o.rotation.y),
                            radiansToPsxAngle(o.rotation.z), o.scale.x, o.scale.y, o.scale.z, o.script.c_str(),
                            o.params[0], o.params[1], o.params[2], o.params[3], o.params[4], o.params[5], o.params[6]);
        if (showMeshes)
            for (const auto& [name, e] : level.entities) {
                std::printf("ent  %s (%zu anim chunks)\n", name.c_str(), e.animationChunks.size());
                for (const auto& m : e.meshes)
                    std::printf("     %-20s %4zu verts %4zu faces bounds (%.0f..%.0f, %.0f..%.0f, %.0f..%.0f)\n",
                                m.name.c_str(), m.vertices.size(), m.faces.size(), m.boundsMin.x, m.boundsMax.x,
                                m.boundsMin.y, m.boundsMax.y, m.boundsMin.z, m.boundsMax.z);
            }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}
