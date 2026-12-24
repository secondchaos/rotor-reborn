// rotorreborn-wadinfo: developer tool that prints the contents of a WAD file.
//   rotorreborn-wadinfo <file.wad> [--objects] [--meshes] [--sounds] [--wav NAME out.wav]
#include <cstdio>
#include <fstream>
#include <string>

#include "assets/level_data.hpp"
#include "assets/psx_audio.hpp"
#include "assets/wad_file.hpp"

using namespace rcsc;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: rotorreborn-wadinfo <file.wad> [--objects] [--meshes] [--sounds] [--wav NAME out.wav]\n");
        return 2;
    }
    bool showObjects = false, showMeshes = false, showSounds = false;
    std::string wavSound, wavFile;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        showObjects |= a == "--objects";
        showMeshes |= a == "--meshes";
        showSounds |= a == "--sounds";
        if (a == "--wav" && i + 2 < argc) {
            wavSound = argv[++i];
            wavFile = argv[++i];
        }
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
        if (showSounds) {
            for (const auto* rec : wad.recordsOfType(WadRecordType::SoundBank))
                for (const auto& s : decodeSoundBank(*rec))
                    std::printf("snd  id %4d %-8s %6d Hz %7zu samples loop %d/%d\n", s.id, s.name.c_str(), s.sampleRate,
                                s.audio.samples.size(), s.audio.loopStart, s.audio.loops ? 1 : 0);
            for (const auto* rec : wad.recordsOfType(WadRecordType::Music)) {
                MusicTrack t = decodeMusic(*rec);
                for (const auto& seg : t.segments)
                    std::printf("mus  %d Hz %zu samples (%.1f s) loop %d\n", t.sampleRate, seg.samples.size(),
                                static_cast<double>(seg.samples.size()) / t.sampleRate, seg.loops ? 1 : 0);
            }
        }
        if (!wavSound.empty()) {
            // Writes one decoded sound as 16 bit mono WAV (for checking the decoder).
            for (const auto* rec : wad.recordsOfType(WadRecordType::SoundBank))
                for (const auto& snd : decodeSoundBank(*rec)) {
                    if (snd.name != wavSound) continue;
                    std::ofstream out(wavFile, std::ios::binary);
                    auto u32 = [&out](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
                    auto u16 = [&out](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
                    std::uint32_t bytes = static_cast<std::uint32_t>(snd.audio.samples.size() * 2);
                    out.write("RIFF", 4); u32(36 + bytes); out.write("WAVEfmt ", 8); u32(16); u16(1); u16(1);
                    u32(static_cast<std::uint32_t>(snd.sampleRate)); u32(static_cast<std::uint32_t>(snd.sampleRate * 2)); u16(2); u16(16);
                    out.write("data", 4); u32(bytes);
                    out.write(reinterpret_cast<const char*>(snd.audio.samples.data()), bytes);
                    std::printf("wrote %s\n", wavFile.c_str());
                    break;
                }
        }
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
