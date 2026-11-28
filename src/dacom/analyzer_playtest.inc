// The game thread supplies only fixed-size records. DACOM's collector owns the files.
constexpr unsigned PlaytestNoteCapacity = 128;
struct PendingNote {
    PlaytestNote note;
    uint64_t qpc, frame, epoch;
    PlaytestCameraPose camera{};
};
struct PlaytestQueue {
    std::atomic<bool> enabled{false};
    std::atomic<unsigned> read{0}, write{0};
    std::atomic<uint64_t> dropped{0};
    PendingNote items[PlaytestNoteCapacity]{};
};
PlaytestQueue playtestQueue;

constexpr unsigned DrawStateCapacity = 4;
struct PendingDrawState {
    FPlaytestDrawState snapshot;
    uint64_t qpc, frame, epoch;
};
struct DrawStateQueue {
    std::atomic<unsigned> read{0}, write{0};
    PendingDrawState items[DrawStateCapacity]{};
};
DrawStateQueue drawStateQueue;

class PlaytestStream {
    static constexpr unsigned Limit = 16 * 1024 * 1024;
    FILE* file = nullptr;
    std::filesystem::path path;
    unsigned bytes = 0;
    bool failed = false;
public:
    void Open(const std::filesystem::path& name) {
        path = name;
        const auto previous = std::filesystem::path(path.wstring() + L".previous");
        // A session belongs to one recorder. Never overwrite a file that already exists.
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW(previous.c_str()) != INVALID_FILE_ATTRIBUTES ||
            _wfopen_s(&file, path.c_str(), L"wbx")) {
            failed = true;
            return;
        }
        setvbuf(file, nullptr, _IOFBF, 64 * 1024);
    }
    void Write(const char* line) {
        if (!file || failed) return;
        const unsigned count = static_cast<unsigned>(strlen(line));
        if (bytes + count > Limit) {
            Flush();
            Close();
            const auto previous = std::filesystem::path(path.wstring() + L".previous");
            if (failed || !MoveFileExW(path.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING) ||
                _wfopen_s(&file, path.c_str(), L"wbx")) {
                failed = true;
                return;
            }
            setvbuf(file, nullptr, _IOFBF, 64 * 1024);
            bytes = 0;
        }
        if (fwrite(line, 1, count, file) != count) failed = true;
        bytes += count;
    }
    void Flush() { if (file && fflush(file)) failed = true; }
    void Close() {
        if (file && fclose(file)) failed = true;
        file = nullptr;
    }
    bool Failed() const { return failed; }
};

class PlaytestCollector {
    static constexpr unsigned FrameSlots = 32;
    static constexpr unsigned GpuPasses = GpuIdCount + WorldGpuCount;
    struct FrameRow {
        uint64_t id = 0, begin = 0, end = 0, draws = 0;
        uint64_t gpu[GpuPasses]{};
        uint64_t skyBytes = 0, shadowBytes = 0, probeBytes = 0;
        uint64_t nebulaBytes = 0, atmosphereBytes = 0, combatLights = 0, transitLights = 0;
        uint32_t gpuMask = 0;
        unsigned phase = 0, preset = 0, loads = 0, hitchMs = 25;
        bool loading = false;
        Event scopes[3]{};
    };
    PlaytestStream frames, annotations;
    FrameRow recent[FrameSlots]{};
    PendingNote contexts[FrameSlots]{};
    unsigned contextCount = 0;
    uint64_t epoch = 0, cursor = 0, first = 1, last = 0;
    uint64_t frequency = 1, nextFlush = 0, nextSkip = 0;
    unsigned hitchCount = 0;
    uint64_t observedDropped = 0;
    uint64_t skippedHitches = 0, skippedEvents = 0;
    bool open = false;

    FrameRow& Row(uint64_t id) {
        auto& row = recent[id % FrameSlots];
        if (row.id != id) { row = {}; row.id = id; }
        return row;
    }

    const FrameRow* ClosestGpu(uint64_t id) const {
        unsigned bestDistance = FrameSlots;
        const FrameRow* best = nullptr;
        for (const auto& row : recent) {
            const auto distance = row.id > id ? row.id - id : id - row.id;
            if (!row.gpuMask || distance >= bestDistance) continue;
            best = &row;
            bestDistance = static_cast<unsigned>(distance);
        }
        return best;
    }

    PendingNote ContextAt(uint64_t time) const {
        for (unsigned i = 0; i < std::min(contextCount, FrameSlots); ++i) {
            const auto& sample = contexts[(contextCount - 1 - i) % FrameSlots];
            if (sample.qpc <= time) return sample;
        }
        return {};
    }

    void WriteContext(const char* kind, const PendingNote& input) {
        const auto& d = input.note.data;
        char line[3800];
        int n = sprintf_s(line,
            "{\"event\":\"%s\",\"qpc\":%llu,\"epoch\":%llu,\"frame\":%llu,"
            "\"system\":%u,\"base\":%u,\"phase\":%u,\"cruise\":%u,\"jump\":%u,"
            "\"ships\":%u,\"hostiles\":%u,\"projectiles\":%u,\"effects\":%u,\"lights\":%u,"
            "\"recent_shot\":%u,\"recent_damage\":%u",
            kind, input.qpc, input.epoch, input.frame, d[0], d[1], d[2], d[3], d[4],
            d[5], d[6], d[7], d[8], d[9], d[10], d[11]);
        const auto& row = recent[input.frame % FrameSlots];
        if (row.id == input.frame && row.end)
            n += sprintf_s(line + n, sizeof(line) - n, ",\"cpu_ticks\":%llu,\"draws\":%llu",
                           row.end - row.begin, row.draws);
        const auto* gpu = input.epoch == epoch ? ClosestGpu(input.frame) : nullptr;
        if (gpu && (gpu->gpuMask & 1))
            n += sprintf_s(line + n, sizeof(line) - n, ",\"gpu_scene_ns\":%llu,\"gpu_frame\":%llu",
                           gpu->gpu[0], gpu->id);
        if (input.note.kind == PlaytestNoteKind::Marker) {
            const auto& c = input.camera;
            const auto finite = [](float v) { return std::isfinite(v); };
            if (c.systemNickname[0] && finite(c.halfFovXDegrees) && c.halfFovXDegrees > 0 &&
                finite(c.halfFovYDegrees) && c.halfFovYDegrees > 0 &&
                std::all_of(std::begin(c.position), std::end(c.position), finite) &&
                std::all_of(std::begin(c.orientation), std::end(c.orientation), finite)) {
                const auto system = Escape(c.systemNickname);
                n += sprintf_s(line + n, sizeof(line) - n,
                    ",\"camera\":{\"system_nickname\":\"%s\",\"position\":[%.9g,%.9g,%.9g],"
                    "\"orientation\":[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g],"
                    "\"half_fov_x_degrees\":%.9g,\"half_fov_y_degrees\":%.9g,"
                    "\"viewport\":[%d,%d,%d,%d],\"surface\":[%u,%u]}",
                    system.c_str(), c.position[0], c.position[1], c.position[2],
                    c.orientation[0], c.orientation[1], c.orientation[2],
                    c.orientation[3], c.orientation[4], c.orientation[5],
                    c.orientation[6], c.orientation[7], c.orientation[8],
                    c.halfFovXDegrees, c.halfFovYDegrees, c.viewport[0], c.viewport[1],
                    c.viewport[2], c.viewport[3], c.surface[0], c.surface[1]);
            }
            n += sprintf_s(line + n, sizeof(line) - n, ",\"recent_ticks\":[");
            // Keep up to 384 frame times across the previous three seconds at common refresh rates.
            const uint64_t cutoff = input.qpc > 3 * frequency ? input.qpc - 3 * frequency : 0;
            bool comma = false;
            for (unsigned i = 0; i < 384; ++i) {
                const auto& sample = timings[(timingCount + i) % 384];
                if (!sample.end || sample.end < cutoff || sample.end > input.qpc) continue;
                n += sprintf_s(line + n, sizeof(line) - n, "%s%llu", comma ? "," : "", sample.ticks);
                comma = true;
                if (n > sizeof(line) - 32) break;
            }
            n += sprintf_s(line + n, sizeof(line) - n, "]");
        }
        sprintf_s(line + n, sizeof(line) - n, "}\n");
        annotations.Write(line);
    }

    void Notes() {
        unsigned read = playtestQueue.read.load(std::memory_order_relaxed);
        const unsigned write = playtestQueue.write.load(std::memory_order_acquire);
        while (read != write) {
            const auto& input = playtestQueue.items[read % PlaytestNoteCapacity];
            if (input.epoch == epoch && input.frame && input.frame > last &&
                (config.load() & 3) && (input.note.kind == PlaytestNoteKind::Context ||
                                        input.note.kind == PlaytestNoteKind::Marker)) break;
            ++read;
            const auto& d = input.note.data;
            char line[768];
            switch (input.note.kind) {
            case PlaytestNoteKind::Settings:
                sprintf_s(line, "{\"event\":\"settings\",\"qpc\":%llu,\"frame\":%llu,"
                          "\"preset\":%u,\"msaa\":%u,\"anisotropy\":%u,\"bloom_ppm\":%u,"
                          "\"detail_distance\":%u,\"object_detail_percent\":%u,\"fps_cap_milli\":%u,"
                          "\"window_mode\":%u,\"hitch_ms\":%u,\"width\":%u,\"height\":%u,"
                          "\"nebula_quality\":%u,\"strong_sunlight\":%u,\"asteroid_surfaces\":%u}\n",
                          input.qpc, input.frame, d[0], d[1], d[2], d[3], d[4], d[5],
                          d[6], d[7], d[8], d[9], d[10], (d[11] >> 4) & 3u,
                          (d[11] >> 6) & 1u, (d[11] >> 7) & 1u);
                annotations.Write(line);
                break;
            case PlaytestNoteKind::Context:
                contexts[contextCount++ % FrameSlots] = input;
                WriteContext("context", input);
                break;
            case PlaytestNoteKind::Marker:
                WriteContext("marker", input);
                break;
            case PlaytestNoteKind::Capture: {
                const auto escaped = Escape(input.note.text);
                sprintf_s(line, "{\"event\":\"capture\",\"qpc\":%llu,\"frame\":%llu,"
                          "\"success\":%u,\"classic\":\"%s-Classic.png\",\"modern\":\"%s-Modern.png\","
                          "\"classic_hresult\":\"0x%08x\",\"modern_hresult\":\"0x%08x\","
                          "\"classic_finished_qpc\":%llu,\"modern_finished_qpc\":%llu,\"request_frame\":%llu}\n",
                          input.qpc, input.frame, d[0], escaped.c_str(), escaped.c_str(), d[1], d[2],
                          (uint64_t(d[5]) << 32) | d[4], (uint64_t(d[7]) << 32) | d[6],
                          (uint64_t(d[9]) << 32) | d[8]);
                annotations.Write(line);
                break;
            }
            }
        }
        playtestQueue.read.store(read, std::memory_order_release);
        WriteDrawStates();
    }

    void WriteDrawStates() {
        unsigned read = drawStateQueue.read.load(std::memory_order_relaxed);
        const unsigned write = drawStateQueue.write.load(std::memory_order_acquire);
        const auto text = [](const char* chars, size_t capacity) {
            return Escape(std::string(chars, strnlen_s(chars, capacity)));
        };
        const auto value = [](float v) { return std::isfinite(v) ? double(v) : 0.0; };
        while (read != write) {
            const auto& input = drawStateQueue.items[read++ % DrawStateCapacity];
            const auto& state = input.snapshot;
            std::string line;
            const auto append = [&line](const char* format, auto... args) {
                char buffer[640];
                const int count = sprintf_s(buffer, format, args...);
                if (count > 0)
                    line.append(buffer, count);
            };
            const auto writeDrawn = [&](const FRpDrawnCall& draw) {
                append("{\"index\":%llu,\"shader_key\":\"0x%llx\",\"stage1\":%u,\"modern_lighting\":%u,"
                       "\"shadow\":%u,\"material\":\"%s\",\"crc\":%u,",
                       draw.index,draw.shaderKey,unsigned(draw.stage1),unsigned(draw.modernLighting),
                       unsigned(draw.shadowPass),text(draw.material,sizeof(draw.material)).c_str(),draw.materialCrc);
                append("\"diffuse\":[%.6g,%.6g,%.6g,%.6g],\"emissive\":[%.6g,%.6g,%.6g,%.6g],",
                       value(draw.diffuse[0]),value(draw.diffuse[1]),value(draw.diffuse[2]),value(draw.diffuse[3]),
                       value(draw.emissive[0]),value(draw.emissive[1]),value(draw.emissive[2]),value(draw.emissive[3]));
                append("\"blend\":{\"enabled\":%u,\"source\":%u,\"destination\":%u,\"op\":%u,\"write_mask\":%u},"
                       "\"depth\":{\"enabled\":%u,\"write\":%u,\"func\":%u,\"stencil\":%u},\"stages\":[",
                       unsigned(draw.blend),unsigned(draw.srcBlend),unsigned(draw.destBlend),
                       unsigned(draw.blendOp),unsigned(draw.writeMask),unsigned(draw.depth),
                       unsigned(draw.depthWrite),unsigned(draw.depthFunc),unsigned(draw.stencil));
                for (unsigned index = 0; index < std::size(draw.stages); ++index) {
                    const auto& stage = draw.stages[index];
                    append("%s{\"color\":[%u,%u,%u],\"alpha\":[%u,%u,%u],\"tex_coord\":%u,\"transform\":%u,"
                           "\"view_bound\":%u,\"texture_id\":%llu,\"view_format\":%u,\"view_dimension\":%u,\"mip_levels\":%u}",
                           index ? "," : "",stage.color[0],stage.color[1],stage.color[2],stage.alpha[0],stage.alpha[1],
                           stage.alpha[2],stage.texCoord,stage.transform,unsigned(stage.viewBound),stage.textureId,
                           stage.viewFormat,stage.viewDimension,stage.mipLevels);
                }
                line += "]}";
            };
            append("{\"event\":\"draw_state\",\"qpc\":%llu,\"epoch\":%llu,\"frame\":%llu,"
                   "\"preset\":%u,\"camera\":\"%s\",\"horizontal_fov\":%.6g,\"vertical_fov\":%.6g,"
                   "\"object_detail\":%.6g,\"detail_distance\":%.6g,\"drawn_truncated\":%u,\"objects\":[",
                   input.qpc,input.epoch,input.frame,unsigned(state.modern),
                   text(state.cameraMode,sizeof(state.cameraMode)).c_str(),value(state.horizontalFov),
                   value(state.verticalFov),value(state.objectDetail),value(state.detailDistance),unsigned(state.drawnTruncated));
            for (unsigned o = 0; o < (std::min)(size_t(state.objectCount), std::size(state.objects)); ++o) {
                const auto& object = state.objects[o];
                append("%s{\"id\":%u,\"archetype_id\":%u,\"archetype\":\"%s\",\"distance\":%.7g,"
                       "\"target\":%u,\"visited\":%u,\"submitted\":%u,\"parts_truncated\":%u,\"parts\":[",
                       o ? "," : "",object.id,object.archetypeId,text(object.archetype,sizeof(object.archetype)).c_str(),
                       value(object.distance),unsigned(object.target),unsigned(object.visited),
                       unsigned(object.submitted),unsigned(object.partsTruncated));
                for (unsigned i = 0; i < (std::min)(size_t(object.partCount), std::size(object.parts)); ++i) {
                    const auto& part = object.parts[i];
                    append("%s{\"name\":\"%s\",\"lod\":%d,\"rank\":%d,\"flags\":%u,\"culled\":%u,"
                           "\"eye_depth\":%.7g,\"pick_distance\":",
                           i ? "," : "",text(part.name,sizeof(part.name)).c_str(),part.lod,part.rank,part.flags,
                           unsigned(part.culled),value(part.eyeDepth));
                    if (part.pickUsedDistance) append("%.7g",value(part.pickDistance));
                    else line += "null";
                    append(",\"ranges_truncated\":%u,\"materials_truncated\":%u,\"ranges\":[",
                           unsigned(part.rangesTruncated),unsigned(part.materialsTruncated));
                    for (unsigned r = 0; r < (std::min)(size_t(part.rangeCount), std::size(part.ranges)); ++r)
                        append("%s%.7g",r ? "," : "",value(part.ranges[r]));
                    line += "],\"materials\":[";
                    for (unsigned m = 0; m < (std::min)(size_t(part.materialCount), std::size(part.materials)); ++m) {
                        const auto& material = part.materials[m];
                        append("%s{\"name\":\"%s\",\"crc\":%u,\"emissive_texture\":%u,\"emissive_color\":%u,\"override\":\"%s\",\"stages\":[",
                               m ? "," : "",text(material.name,sizeof(material.name)).c_str(),material.crc,
                               unsigned(material.emissiveTexture),unsigned(material.emissiveColor),
                               text(material.overrideName,sizeof(material.overrideName)).c_str());
                        for (unsigned stage = 0; stage < std::size(material.stages); ++stage) {
                            const auto& bound = material.stages[stage];
                            constexpr const char* roles[] = {"other", "base", "emissive", "environment"};
                            append("%s{\"role\":\"%s\",\"texture_bound\":%u,\"color_op\":%d,\"tex_coord\":%d}",
                                   stage ? "," : "",roles[unsigned(bound.role)],unsigned(bound.textureBound),
                                   bound.colorOp,bound.texCoord);
                        }
                        line += "],\"drawn\":[";
                        const auto end = (std::min)({size_t(material.firstDraw) + material.drawCount,
                                                     size_t(state.drawnCount),std::size(state.drawn)});
                        for (size_t j = material.firstDraw; j < end; ++j) {
                            if (j != material.firstDraw) line += ',';
                            const auto& entry = state.drawn[j];
                            line += "{\"call\":";
                            writeDrawn(entry.call);
                            line += ",\"preceding\":";
                            if (entry.preceding.index) writeDrawn(entry.preceding);
                            else line += "null";
                            line += '}';
                        }
                        line += "]}";
                    }
                    line += "]}";
                }
                line += "]}";
            }
            line += "]}\n";
            annotations.Write(line.c_str());
        }
        drawStateQueue.read.store(read, std::memory_order_release);
    }

    static unsigned GpuId(unsigned slot) {
        return slot < GpuIdCount ? LegacyIdCount + slot : unsigned(WorldGpuId(slot - GpuIdCount));
    }

    static int WriteGpu(char* line, size_t capacity, const FrameRow* sample) {
        int used = 0;
        for (unsigned i = 0; sample && i < GpuPasses; ++i) {
            if (!(sample->gpuMask & (1u << i))) continue;
            used += sprintf_s(line + used, capacity - used, "%s\"%s\":%llu",
                              used ? "," : "", Names[GpuId(i)], sample->gpu[i]);
        }
        return used;
    }

    void WriteFrame(const FrameRow& row) {
        char line[1800];
        const auto ticks = row.end - row.begin;
        const unsigned phase = row.loading && row.phase != unsigned(PlaytestPhase::Inactive) ?
            unsigned(PlaytestPhase::Loading) : row.phase;
        int n = sprintf_s(line, "{\"event\":\"frame\",\"epoch\":%llu,\"frame\":%llu,\"qpc\":%llu,"
                          "\"cpu_ticks\":%llu,\"phase\":%u,\"preset\":%u,\"draws\":%llu,"
                          "\"sky_bytes\":%llu,\"shadow_bytes\":%llu,\"probe_bytes\":%llu,"
                          "\"nebula_bytes\":%llu,\"atmosphere_bytes\":%llu,"
                          "\"combat_lights\":%llu,\"transit_lights\":%llu,\"gpu_ns\":{",
                          epoch, row.id, row.end, ticks, phase, row.preset, row.draws,
                          row.skyBytes, row.shadowBytes, row.probeBytes, row.nebulaBytes,
                          row.atmosphereBytes, row.combatLights, row.transitLights);
        n += WriteGpu(line + n, sizeof(line) - n, &row);
        sprintf_s(line + n, sizeof(line) - n, "}}\n");
        frames.Write(line);
        if (phase == unsigned(PlaytestPhase::Inactive) || ticks * 1000 < row.hitchMs * frequency)
            return;
        if (row.end >= nextSkip) {
            nextSkip = row.end + frequency;
            hitchCount = 0;
        }
        // At the default 25 ms threshold, a full second can contain up
        // to 41 qualifying frames including the window's first boundary.
        if (hitchCount++ >= 48) {
            ++skippedHitches;
            return;
        }
        const auto* gpu = ClosestGpu(row.id);
        const auto context = ContextAt(row.end);
        const auto& d = context.note.data;
        n = sprintf_s(line,
            "{\"event\":\"hitch\",\"epoch\":%llu,\"frame\":%llu,\"qpc\":%llu,"
            "\"cpu_ticks\":%llu,\"phase\":%u,\"preset\":%u,\"draws\":%llu,"
            "\"load_scopes\":%u,\"context_qpc\":%llu,\"system\":%u,\"base\":%u,\"cruise\":%u,\"jump\":%u,"
            "\"ships\":%u,\"hostiles\":%u,\"projectiles\":%u,\"effects\":%u,\"lights\":%u,"
            "\"gpu_frame\":%llu,\"gpu_ns\":{",
            epoch, row.id, row.end, ticks, phase, row.preset, row.draws, row.loads, context.qpc,
            d[0], d[1], d[3], d[4], d[5], d[6], d[7], d[8], d[9], gpu ? gpu->id : 0);
        n += WriteGpu(line + n, sizeof(line) - n, gpu);
        n += sprintf_s(line + n, sizeof(line) - n, "},\"scopes\":[");
        bool comma = false;
        for (const auto& scope : row.scopes) {
            if (!scope.self) break;
            n += sprintf_s(line + n, sizeof(line) - n, "%s{\"name\":\"%s\",\"self_ticks\":%llu}",
                           comma ? "," : "", Names[scope.id], scope.self);
            comma = true;
        }
        sprintf_s(line + n, sizeof(line) - n, "]}\n");
        annotations.Write(line);
    }

    void FinishFrames(uint64_t through) {
        for (; first <= through; ++first) {
            const auto& row = recent[first % FrameSlots];
            if (row.id == first && row.end) WriteFrame(row);
        }
    }

    struct FrameTiming { uint64_t end, ticks; };
    FrameTiming timings[384]{};
    unsigned timingCount = 0;

public:
    bool Open(const std::filesystem::path& dir, uint64_t qpcFrequency) {
        frequency = qpcFrequency;
        frames.Open(dir / L"playtest-frames.jsonl");
        annotations.Open(dir / L"playtest-events.jsonl");
        if (frames.Failed() || annotations.Failed()) { Close(); return false; }
        char line[128];
        sprintf_s(line, "{\"event\":\"start\",\"schema\":1,\"frequency\":%llu}\n", frequency);
        annotations.Write(line);
        open = true;
        return true;
    }
    void Consume(uint64_t nextEpoch, uint64_t count, const Event* history) {
        if (!open) return;
        if (epoch != nextEpoch) {
            FinishFrames(last);
            std::fill(std::begin(recent), std::end(recent), FrameRow{});
            observedDropped = 0;
            epoch = nextEpoch; cursor = last = 0; first = 1;
        }
        const uint64_t inputDrops = dropped.load();
        if (inputDrops > observedDropped) skippedEvents += inputDrops - observedDropped;
        observedDropped = inputDrops;
        const uint64_t available = count > History ? count - History : 0;
        if (cursor < available) { skippedEvents += available - cursor; cursor = available; }
        for (; cursor < count; ++cursor) {
            const Event& e = history[cursor % History];
            // Focus on the client frame and its render-thread scopes. Async work has its own trace.
            if (!e.frame || e.frame < first) continue;
            if (e.frame > first && e.frame - first >= FrameSlots)
                FinishFrames(e.frame - FrameSlots + 1);
            auto& row = Row(e.frame);
            if (e.kind == GpuDuration) {
                for (unsigned pass = 0; pass < GpuPasses; ++pass) {
                    if (GpuId(pass) != e.id) continue;
                    row.gpu[pass] = e.value;
                    row.gpuMask |= 1u << pass;
                    break;
                }
            } else if (e.kind == Counter) {
                if (e.id == unsigned(Id::PlaytestFrameState)) {
                    row.phase = unsigned(e.value & 0xff);
                    row.preset = unsigned((e.value >> 8) & 1);
                    if (e.value >> 16) row.hitchMs = unsigned(e.value >> 16);
                } else if (e.id == unsigned(Id::PlaytestDraws)) row.draws += e.value;
                else if (e.id == unsigned(Id::PlaytestSkyBytes)) row.skyBytes = e.value;
                else if (e.id == unsigned(Id::PlaytestSunShadowBytes)) row.shadowBytes = e.value;
                else if (e.id == unsigned(Id::PlaytestProbeBytes)) row.probeBytes = e.value;
                else if (e.id == unsigned(Id::PlaytestNebulaBytes)) row.nebulaBytes = e.value;
                else if (e.id == unsigned(Id::PlaytestAtmosphereBytes)) row.atmosphereBytes = e.value;
                else if (e.id == unsigned(Id::PlaytestCombatLights)) row.combatLights = e.value;
                else if (e.id == unsigned(Id::PlaytestTransitLights)) row.transitLights = e.value;
            } else if (e.id == unsigned(Id::Frame)) {
                row.begin = e.begin; row.end = e.end;
                timings[timingCount++ % 384] = {e.end, e.end - e.begin};
                last = std::max(last, e.frame);
            } else {
                const bool loading = (e.flags & Loading) || e.id == unsigned(Id::Loading);
                if (loading) row.loading = true;
                if (loading || e.id == unsigned(Id::FileRead)) ++row.loads;
                for (unsigned i = 0; i < 3; ++i) {
                    if (e.self <= row.scopes[i].self) continue;
                    for (unsigned j = 2; j > i; --j) row.scopes[j] = row.scopes[j - 1];
                    row.scopes[i] = e;
                    break;
                }
            }
        }
        Notes();
        // RP11's query pool holds eight frames. Allow late results without waiting on the GPU.
        if (last > 12) FinishFrames(last - 12);
        const uint64_t now = Now();
        if (now >= nextFlush) {
            nextFlush = now + frequency;
            Loss();
            frames.Flush();
            annotations.Flush();
        }
    }
    void Loss() {
        const uint64_t lostNotes = playtestQueue.dropped.exchange(0);
        if (!skippedHitches && !skippedEvents && !lostNotes) return;
        char line[160];
        sprintf_s(line, "{\"event\":\"loss\",\"qpc\":%llu,\"hitches\":%llu,\"events\":%llu,\"notes\":%llu}\n",
                  Now(), skippedHitches, skippedEvents, lostNotes);
        annotations.Write(line);
        skippedHitches = skippedEvents = 0;
    }
    void Close() {
        if (open) { FinishFrames(last); Loss(); open = false; }
        frames.Close();
        annotations.Close();
    }
    bool Failed() const { return frames.Failed() || annotations.Failed(); }
};
