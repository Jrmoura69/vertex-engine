// Vertex Editor - Linha do Tempo: regua de segundos com trilhas e quadros-
// chave (Engine/Scenes/Timeline). A agulha mostra a cena naquela hora
// (previa), Tocar anima no proprio editor e Gravar transforma o que voce
// mexe na cena (mover, girar, ligar...) em quadros na hora da agulha.
//
// A previa nao estraga a cena: os valores originais sao guardados e voltam
// ao parar (Parar, Play, salvar, trocar de dono ou fechar o painel).

#include "EditorApp.h"
#include "EditorTheme.h"
#include "Scenes/Timeline.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace VertexEditor
{
    namespace
    {
        using Vertex::TimelineProperty;
        using Vertex::TimelineValueKind;
        namespace Eval = Vertex::TimelineEval;

        std::uint32_t TrackColor(TimelineProperty property)
        {
            switch (property)
            {
            case TimelineProperty::Position: return IM_COL32(255, 110, 100, 255);
            case TimelineProperty::Rotation: return IM_COL32(110, 220, 120, 255);
            case TimelineProperty::Scale: return IM_COL32(100, 160, 255, 255);
            case TimelineProperty::Active: return IM_COL32(255, 210, 80, 255);
            case TimelineProperty::Color: return IM_COL32(240, 120, 220, 255);
            case TimelineProperty::LightIntensity:
            case TimelineProperty::LightColor: return IM_COL32(255, 170, 70, 255);
            case TimelineProperty::Sound: return IM_COL32(200, 140, 255, 255);
            case TimelineProperty::Event: return IM_COL32(230, 230, 230, 255);
            default: return IM_COL32(80, 220, 230, 255);   // camera
            }
        }

        std::string FileName(const std::string& path)
        {
            const size_t slash = path.find_last_of("/\\");
            return slash == std::string::npos ? path : path.substr(slash + 1);
        }

        bool Differs(const Vertex::Vector3& a, const Vertex::Vector3& b, float epsilon)
        {
            return std::fabs(a.x - b.x) > epsilon || std::fabs(a.y - b.y) > epsilon || std::fabs(a.z - b.z) > epsilon;
        }

        // Propriedades que o modo Gravar acompanha num objeto.
        std::vector<TimelineProperty> Recordable(const Vertex::GameObject& object)
        {
            std::vector<TimelineProperty> list = { TimelineProperty::Position, TimelineProperty::Rotation, TimelineProperty::Scale,
                                                   TimelineProperty::Active };
            if (object.HasGPUMesh() || object.GetMesh()) list.push_back(TimelineProperty::Color);
            if (object.HasLight())
            {
                list.push_back(TimelineProperty::LightIntensity);
                list.push_back(TimelineProperty::LightColor);
            }
            return list;
        }

        std::string AppliedKey(std::uint64_t id, TimelineProperty property)
        {
            return std::to_string(id) + ":" + Eval::PropertyId(property);
        }
    }

    Vertex::GameObject* EditorApp::TimelineOwner()
    {
        return timelineOwner ? FindById(timelineOwner) : nullptr;
    }

    Vertex::Timeline* EditorApp::CurrentTimeline()
    {
        Vertex::GameObject* owner = TimelineOwner();
        if (!owner || owner->GetTimelines().empty()) return nullptr;
        timelineIndex = std::clamp(timelineIndex, 0, static_cast<int>(owner->GetTimelines().size()) - 1);
        return &owner->GetTimelines()[static_cast<size_t>(timelineIndex)];
    }

    void EditorApp::SnapshotForTimeline(Vertex::GameObject* object)
    {
        if (!object || timelineSnapshot.count(object->GetId())) return;
        TimelineSnap snap;
        snap.transform = object->GetTransform();
        snap.active = object->IsActive();
        snap.color = object->GetMaterial().GetBaseColor();
        snap.hasLight = object->HasLight();
        if (snap.hasLight)
        {
            snap.lightIntensity = object->GetLight().intensity;
            snap.lightColor = object->GetLight().color;
        }
        timelineSnapshot[object->GetId()] = snap;
    }

    void EditorApp::StartTimelinePreview()
    {
        if (timelinePreview || IsPlaying()) return;
        timelinePreview = true;
        timelineApplied.clear();
    }

    void EditorApp::StopTimelinePreview()
    {
        if (!timelinePreview && timelineSnapshot.empty() && !timelineCameraSaved)
        {
            timelinePlaying = timelineRecording = false;
            return;
        }

        // Volta so o que a previa mexeu (outros ajustes feitos no meio ficam).
        for (const auto& [id, snap] : timelineSnapshot)
        {
            Vertex::GameObject* object = FindById(id);
            if (!object) continue;
            auto touched = [this, id = id](TimelineProperty property) { return timelineTouched.count(AppliedKey(id, property)) > 0; };
            if (touched(TimelineProperty::Position)) object->GetTransform().position = snap.transform.position;
            if (touched(TimelineProperty::Rotation)) object->GetTransform().rotation = snap.transform.rotation;
            if (touched(TimelineProperty::Scale)) object->GetTransform().scale = snap.transform.scale;
            if (touched(TimelineProperty::Active) && object->IsActive() != snap.active) object->SetActive(snap.active);
            if (touched(TimelineProperty::Color)) object->GetMaterial().SetBaseColor(snap.color);
            if (snap.hasLight && object->HasLight())
            {
                if (touched(TimelineProperty::LightIntensity)) object->GetLight().intensity = snap.lightIntensity;
                if (touched(TimelineProperty::LightColor)) object->GetLight().color = snap.lightColor;
            }
        }
        timelineTouched.clear();

        if (timelineCameraSaved) scene.SetCamera(timelineCameraSnap);
        timelineSnapshot.clear();
        timelineCameraSaved = false;
        timelineApplied.clear();
        timelinePreview = timelinePlaying = timelineRecording = false;
    }

    void EditorApp::RecordTimelineChanges(Vertex::GameObject& owner, Vertex::Timeline& timeline)
    {
        const float time = timelineView.time;
        const double now = static_cast<double>(SDL_GetTicks()) / 1000.0;

        auto record = [&](Vertex::GameObject* object, TimelineProperty property, const Vertex::Vector3& current, const Vertex::Vector3& before)
        {
            if (now - timelineUndoTime > 0.8)
            {
                RecordUndo("Gravar na linha do tempo");
                timelineUndoTime = now;
            }

            const std::string target = (!object || object == &owner) ? std::string() : std::string(object->GetName());
            const bool isNew = timeline.FindTrack(target, property) == nullptr;
            Vertex::TimelineTrack& track = timeline.GetOrAddTrack(target, property);

            // Trilha nova: guarda o valor de antes na hora 0 (anima "de onde estava").
            if (isNew && track.keys.empty() && time > 0.001f) track.SetKey(0.0f, before);

            track.SetKey(time, current, std::string(), property == TimelineProperty::Active ? Vertex::Ease::Step : Vertex::Ease::Smooth);
            if (object) timelineTouched.insert(AppliedKey(object->GetId(), property));
            ++timelineRecorded;
        };

        // Objetos acompanhados: alvos das trilhas, o dono e o escolhido.
        std::vector<Vertex::GameObject*> watched;
        auto watch = [&watched](Vertex::GameObject* object)
        {
            if (object && std::find(watched.begin(), watched.end(), object) == watched.end()) watched.push_back(object);
        };
        watch(&owner);
        watch(GetSelected());
        for (const Vertex::TimelineTrack& track : timeline.tracks)
            if (!Eval::IsCamera(track.property)) watch(Eval::ResolveTarget(scene, owner, track.target));

        for (Vertex::GameObject* object : watched)
        {
            for (TimelineProperty property : Recordable(*object))
            {
                Vertex::Vector3 current;
                if (!Eval::Read(scene, object, property, current)) continue;
                const std::string key = AppliedKey(object->GetId(), property);
                const auto applied = timelineApplied.find(key);

                if (applied == timelineApplied.end())
                {
                    SnapshotForTimeline(object);   // guarda como era antes de qualquer mudanca
                    timelineApplied[key] = current;
                    continue;
                }

                const float epsilon = property == TimelineProperty::Rotation ? 0.01f : 0.0005f;
                if (Differs(current, applied->second, epsilon))
                {
                    SnapshotForTimeline(object);
                    record(object, property, current, applied->second);
                    timelineApplied[key] = current;
                }
            }
        }

        // Vista do editor = camera do jogo: voar com a vista grava a camera.
        if (timelineViewCamera)
        {
            const Vertex::Vector3 position = editorCamera.GetPosition();
            const Vertex::Vector3 rotation = editorCamera.GetRotation() * (180.0f / 3.14159265f);
            const auto p = timelineApplied.find("cam:position");
            const auto r = timelineApplied.find("cam:rotation");

            if (p != timelineApplied.end() && r != timelineApplied.end() &&
                (Differs(position, p->second, 0.001f) || Differs(rotation, r->second, 0.01f)))
            {
                if (!timelineCameraSaved) { timelineCameraSnap = scene.GetCamera(); timelineCameraSaved = true; }
                record(nullptr, TimelineProperty::CameraPosition, position, p->second);
                record(nullptr, TimelineProperty::CameraRotation, rotation, r->second);
            }
        }
    }

    void EditorApp::ApplyTimelinePreview(Vertex::GameObject& owner, Vertex::Timeline& timeline)
    {
        for (const Vertex::TimelineTrack& track : timeline.tracks)
        {
            if (!track.enabled || Eval::Kind(track.property) == TimelineValueKind::Trigger || track.keys.empty()) continue;

            if (Eval::IsCamera(track.property))
            {
                if (!timelineCameraSaved) { timelineCameraSnap = scene.GetCamera(); timelineCameraSaved = true; }
            }
            else if (Vertex::GameObject* target = Eval::ResolveTarget(scene, owner, track.target))
            {
                SnapshotForTimeline(target);
                timelineTouched.insert(AppliedKey(target->GetId(), track.property));
            }
        }

        Eval::Apply(scene, owner, timeline, timelineView.time);

        // O que ficou depois de aplicar (o Gravar compara com isso no proximo frame).
        std::vector<Vertex::GameObject*> watched = { &owner };
        if (Vertex::GameObject* selected = GetSelected()) watched.push_back(selected);
        for (const Vertex::TimelineTrack& track : timeline.tracks)
            if (!Eval::IsCamera(track.property))
                if (Vertex::GameObject* target = Eval::ResolveTarget(scene, owner, track.target)) watched.push_back(target);

        for (Vertex::GameObject* object : watched)
        {
            SnapshotForTimeline(object);
            for (TimelineProperty property : Recordable(*object))
            {
                Vertex::Vector3 value;
                if (Eval::Read(scene, object, property, value)) timelineApplied[AppliedKey(object->GetId(), property)] = value;
            }
        }

        if (timelineViewCamera)
        {
            const Vertex::Camera& camera = scene.GetCamera();
            editorCamera.SetPosition(camera.GetPosition());
            editorCamera.SetRotation(camera.GetRotation());
            editorCamera.SetFOV(camera.GetFOV());
            focusAnimating = false;
            timelineApplied["cam:position"] = camera.GetPosition();
            timelineApplied["cam:rotation"] = camera.GetRotation() * (180.0f / 3.14159265f);
        }
    }

    void EditorApp::UpdateTimelineEditor(float deltaTime)
    {
        if (IsPlaying() || !showTimeline)
        {
            if (timelinePreview || !timelineSnapshot.empty()) StopTimelinePreview();
            return;
        }

        if (!timelinePreview) return;

        Vertex::GameObject* owner = TimelineOwner();
        Vertex::Timeline* timeline = CurrentTimeline();

        if (!owner || !timeline)
        {
            StopTimelinePreview();
            return;
        }

        if (timelineRecording) RecordTimelineChanges(*owner, *timeline);

        if (timelinePlaying)
        {
            timelineView.time += deltaTime * timeline->speed;

            if (timelineView.time >= timeline->length)
            {
                if (timeline->loop)
                {
                    timelineView.time = std::fmod(timelineView.time, std::max(timeline->length, 0.01f));
                }
                else
                {
                    timelineView.time = timeline->length;
                    timelinePlaying = false;
                }
            }
        }

        ApplyTimelinePreview(*owner, *timeline);
    }

    void EditorApp::DrawTimeline()
    {
        if (!PanelBegin("Timeline"))
        {
            PanelEnd("Timeline");
            return;
        }

        // Dono: o objeto escolhido (se tiver linhas do tempo) ou o ultimo usado.
        Vertex::GameObject* selected = GetSelected();
        Vertex::GameObject* owner = TimelineOwner();

        if (selected && selected != owner && !selected->GetTimelines().empty())
        {
            StopTimelinePreview();
            timelineOwner = selected->GetId();
            timelineIndex = 0;
            timelineFitPending = true;
            owner = selected;
        }

        if (!owner && selected)
        {
            owner = selected;
            timelineOwner = selected->GetId();
        }

        if (!owner)
        {
            VertexLayout::Title("Linha do Tempo", VxIcon::Animation);
            VertexLayout::Text("Escolha um objeto na Hierarquia para animar (porta, elevador, câmera, luz...).", true);
            PanelEnd("Timeline");
            return;
        }

        if (owner->GetTimelines().empty())
        {
            VertexLayout::Title(("Linha do Tempo — " + std::string(owner->GetName())).c_str(), VxIcon::Animation);
            VertexLayout::TextWrapped("Anime coisas no tempo: porta subindo, elevador, luz piscando, câmera de cutscene, som e eventos na hora certa. "
                                      "Crie e aperte Gravar: mexa nos objetos na cena e a Vertex cria os quadros-chave.", true);
            VertexLayout::Spacing(4.0f);

            if (VertexButton(("Criar linha do tempo em \"" + std::string(owner->GetName()) + "\"").c_str(), VxButtonStyle::Primary, VxIcon::Plus))
            {
                RecordUndo("Nova linha do tempo");
                owner->GetTimelines().push_back(Vertex::Timeline());
                timelineIndex = 0;
                timelineView = VertexTimelineCanvas::State();
                timelineFitPending = true;
            }

            PanelEnd("Timeline");
            return;
        }

        Vertex::Timeline& timeline = *CurrentTimeline();

        // ---------------------------------------------------------- barra
        {
            std::vector<std::string> names;
            for (const Vertex::Timeline& t : owner->GetTimelines()) names.push_back(t.name);
            std::vector<const char*> items;
            for (const std::string& n : names) items.push_back(n.c_str());

            VertexLayout::Text((std::string(owner->GetName()) + ":").c_str(), true);
            VertexLayout::SameLine();
            VertexLayout::PushId("escolha");
            if (VertexProperty::Begin("##linhaEscolha", 1.0f))
            {
                int index = timelineIndex;
                if (VertexProperty::Enum("##linha", index, items.data(), static_cast<int>(items.size())).changed)
                {
                    StopTimelinePreview();
                    timelineIndex = index;
                    timelineFitPending = true;
                }
                VertexProperty::End();
            }
            VertexLayout::PopId();
        }

        const bool wasPlaying = timelinePlaying;

        if (VertexButton("##inicio", VxButtonStyle::Ghost, VxIcon::ArrowLeft))
        {
            StartTimelinePreview();
            timelineView.time = 0.0f;
        }
        VertexLayout::Tooltip("Voltar ao começo");
        VertexLayout::SameLine();

        if (VertexButton(wasPlaying ? "##pausar" : "##tocar", VxButtonStyle::Ghost, wasPlaying ? VxIcon::Pause : VxIcon::Play))
        {
            StartTimelinePreview();
            if (!wasPlaying && timelineView.time >= timeline.length - 0.001f) timelineView.time = 0.0f;
            timelinePlaying = !wasPlaying;
        }
        VertexLayout::Tooltip(wasPlaying ? "Pausar" : "Tocar no editor (a cena volta como era ao parar)");
        VertexLayout::SameLine();

        if (VertexButton("##parar", VxButtonStyle::Ghost, VxIcon::Stop))
        {
            StopTimelinePreview();
            timelineView.time = 0.0f;
        }
        VertexLayout::Tooltip("Parar: a cena volta como era");
        VertexLayout::SameLine();

        if (timelineRecording) VertexLayout::Dot(IM_COL32(255, 70, 70, 255), 5.0f);
        if (VertexButton(timelineRecording ? "Gravando##rec" : "Gravar##rec", timelineRecording ? VxButtonStyle::Danger : VxButtonStyle::Secondary))
        {
            if (timelineRecording)
            {
                timelineRecording = false;
            }
            else
            {
                StartTimelinePreview();
                timelineRecording = true;
                timelinePlaying = false;
                Notify("Gravando: leve a agulha até uma hora e mexa nos objetos na cena", VxNotifyKind::Info);
            }
        }
        VertexLayout::Tooltip("Ligado: mover, girar, escalar, ligar/desligar, cor e luz viram quadros na hora da agulha");
        VertexLayout::SameLine();

        bool viewCamera = timelineViewCamera;
        if (VertexButton(viewCamera ? "Vendo pela câmera##cam" : "Ver pela câmera##cam", viewCamera ? VxButtonStyle::Primary : VxButtonStyle::Ghost,
                         VxIcon::Camera))
        {
            timelineViewCamera = !viewCamera;
            StartTimelinePreview();
            timelineApplied.erase("cam:position");
            timelineApplied.erase("cam:rotation");
        }
        VertexLayout::Tooltip("A vista do editor vira a câmera do jogo. Com Gravar ligado, voar com a vista grava a câmera (cutscenes).");
        VertexLayout::SameLine();

        char clock[64];
        std::snprintf(clock, sizeof(clock), "   %.2f / %.2f s", timelineView.time, timeline.length);
        VertexLayout::Text(clock);

        if (!timelinePreview)
        {
            VertexLayout::SameLine();
            VertexLayout::Text("   (prévia desligada: clique na régua)", true);
        }

        // ---------------------------------------------------------- linhas
        std::vector<VxTimelineRowView> rows;

        for (const Vertex::TimelineTrack& track : timeline.tracks)
        {
            VxTimelineRowView row;
            const std::string who = Eval::IsCamera(track.property) ? std::string("Câmera do jogo")
                                  : track.target.empty() ? std::string(owner->GetName()) : track.target;
            row.label = Eval::IsCamera(track.property) ? std::string(Eval::PropertyName(track.property)) : who + " · " + Eval::PropertyName(track.property);
            row.color = TrackColor(track.property);
            row.dimmed = !track.enabled;
            row.connect = Eval::Kind(track.property) != TimelineValueKind::Trigger && Eval::Kind(track.property) != TimelineValueKind::Toggle;

            for (const Vertex::TimelineKey& key : track.keys)
            {
                VxTimelineKeyView view;
                view.time = key.time;
                view.step = key.ease == Vertex::Ease::Step || Eval::Kind(track.property) == TimelineValueKind::Toggle;
                if (track.property == TimelineProperty::Sound) view.label = key.text.empty() ? "(som?)" : FileName(key.text);
                else if (track.property == TimelineProperty::Event) view.label = key.text;
                else if (track.property == TimelineProperty::Active) view.label = key.value.x > 0.5f ? "liga" : "desliga";
                row.keys.push_back(view);
            }

            rows.push_back(row);
        }

        const float propertiesWidth = 330.0f;
        const float canvasWidth = std::max(VertexLayout::AvailableWidth() - propertiesWidth - 8.0f, 240.0f);
        const float canvasHeight = std::max(VertexLayout::AvailableHeight() - 6.0f, 90.0f);

        if (timelineFitPending)
        {
            VertexTimelineCanvas::Fit(timelineView, timeline.length, canvasWidth);
            timelineFitPending = false;
        }

        timelineView.selectedRow = std::min(timelineView.selectedRow, static_cast<int>(rows.size()) - 1);
        if (timelineView.selectedRow >= 0 &&
            timelineView.selectedKey >= static_cast<int>(timeline.tracks[static_cast<size_t>(timelineView.selectedRow)].keys.size()))
            timelineView.selectedKey = -1;

        const VxTimelineCanvasResult result = VertexTimelineCanvas::Draw("##linhaDoTempo", canvasWidth, canvasHeight, timelineView, rows, timeline.length);

        if (result.timeChanged)
        {
            StartTimelinePreview();
            timelinePlaying = false;
        }

        if (result.keyMoved && timelineView.selectedRow >= 0 && timelineView.selectedKey >= 0)
        {
            Vertex::TimelineTrack& track = timeline.tracks[static_cast<size_t>(timelineView.selectedRow)];
            Vertex::TimelineKey& key = track.keys[static_cast<size_t>(timelineView.selectedKey)];

            if (std::fabs(key.time - result.moveTime) > 1e-5f)
            {
                if (static_cast<double>(SDL_GetTicks()) / 1000.0 - timelineUndoTime > 0.8)
                {
                    RecordUndo("Mover quadro");
                    timelineUndoTime = static_cast<double>(SDL_GetTicks()) / 1000.0;
                }
                key.time = result.moveTime;
                const Vertex::TimelineKey moved = key;
                track.Sort();
                for (size_t k = 0; k < track.keys.size(); ++k)
                    if (track.keys[k] == moved) timelineView.selectedKey = static_cast<int>(k);
            }
        }

        if (result.addKey && result.addRow >= 0 && result.addRow < static_cast<int>(timeline.tracks.size()))
        {
            RecordUndo("Novo quadro");
            Vertex::TimelineTrack& track = timeline.tracks[static_cast<size_t>(result.addRow)];
            Vertex::Vector3 value(1.0f, 0.0f, 0.0f);
            Vertex::GameObject* target = Eval::IsCamera(track.property) ? nullptr : Eval::ResolveTarget(scene, *owner, track.target);
            if (!Eval::Sample(track, result.addTime, value)) Eval::Read(scene, target, track.property, value);
            const std::string text = track.property == TimelineProperty::Event ? std::string("Evento") : std::string();
            timelineView.selectedKey = track.SetKey(result.addTime, value, text);
            timelineView.selectedRow = result.addRow;
        }

        if (result.deleteKey && timelineView.selectedRow >= 0 && timelineView.selectedKey >= 0)
        {
            RecordUndo("Apagar quadro");
            auto& keys = timeline.tracks[static_cast<size_t>(timelineView.selectedRow)].keys;
            keys.erase(keys.begin() + timelineView.selectedKey);
            timelineView.selectedKey = -1;
        }

        if (result.rowContext) VertexContextMenu::OpenPopup("##menuTrilha");

        if (VertexContextMenu::BeginPopup("##menuTrilha"))
        {
            const int row = timelineView.selectedRow;
            if (row >= 0 && row < static_cast<int>(timeline.tracks.size()))
            {
                Vertex::TimelineTrack& track = timeline.tracks[static_cast<size_t>(row)];
                if (timelineView.selectedKey >= 0 && VertexContextMenu::Item("Apagar quadro", VxIcon::Trash))
                {
                    RecordUndo("Apagar quadro");
                    track.keys.erase(track.keys.begin() + timelineView.selectedKey);
                    timelineView.selectedKey = -1;
                }
                if (VertexContextMenu::Item("Quadro na agulha", VxIcon::Plus))
                {
                    RecordUndo("Novo quadro");
                    Vertex::Vector3 value(1.0f, 0.0f, 0.0f);
                    Vertex::GameObject* target = Eval::IsCamera(track.property) ? nullptr : Eval::ResolveTarget(scene, *owner, track.target);
                    if (!Eval::Read(scene, target, track.property, value)) Eval::Sample(track, timelineView.time, value);
                    timelineView.selectedKey = track.SetKey(timelineView.time, value, track.property == TimelineProperty::Event ? "Evento" : "");
                }
                if (VertexContextMenu::Item(track.enabled ? "Desligar trilha" : "Ligar trilha", VxIcon::Power))
                {
                    RecordUndo("Ligar/desligar trilha");
                    track.enabled = !track.enabled;
                }
                if (VertexContextMenu::Item("Apagar trilha", VxIcon::Trash))
                {
                    RecordUndo("Apagar trilha");
                    timeline.tracks.erase(timeline.tracks.begin() + row);
                    timelineView.selectedRow = -1;
                    timelineView.selectedKey = -1;
                }
            }
            VertexContextMenu::End();
        }

        // ---------------------------------------------------------- lado direito
        VertexLayout::SameLine();
        if (VertexLayout::BeginChild("##linhaPropriedades", canvasHeight, false, propertiesWidth))
        {
            if (VertexButton("Trilha##nova", VxButtonStyle::Secondary, VxIcon::Plus)) VertexContextMenu::OpenPopup("##novaTrilha");
            VertexLayout::Tooltip("Animar uma propriedade do objeto escolhido (ou da câmera do jogo)");
            VertexLayout::SameLine();
            if (VertexButton("Nova##linha", VxButtonStyle::Ghost, VxIcon::NewFile))
            {
                RecordUndo("Nova linha do tempo");
                StopTimelinePreview();
                Vertex::Timeline fresh;
                fresh.name = "Animação " + std::to_string(owner->GetTimelines().size() + 1);
                owner->GetTimelines().push_back(fresh);
                timelineIndex = static_cast<int>(owner->GetTimelines().size()) - 1;
                timelineView = VertexTimelineCanvas::State();
                timelineFitPending = true;
                VertexLayout::EndChild();
                PanelEnd("Timeline");
                return;
            }
            VertexLayout::Tooltip("Outra linha do tempo neste objeto");
            VertexLayout::SameLine();
            if (VertexButton("##apagarLinha", VxButtonStyle::Ghost, VxIcon::Trash))
            {
                RecordUndo("Apagar linha do tempo");
                StopTimelinePreview();
                owner->GetTimelines().erase(owner->GetTimelines().begin() + timelineIndex);
                timelineIndex = 0;
                VertexLayout::EndChild();
                PanelEnd("Timeline");
                return;
            }
            VertexLayout::Tooltip("Apagar esta linha do tempo");

            if (VertexContextMenu::BeginPopup("##novaTrilha"))
            {
                Vertex::GameObject* subject = selected ? selected : owner;
                const std::string target = subject == owner ? std::string() : std::string(subject->GetName());
                const std::string who = subject->GetName();
                std::vector<TimelineProperty> options = { TimelineProperty::Position, TimelineProperty::Rotation, TimelineProperty::Scale,
                                                          TimelineProperty::Active, TimelineProperty::Color };
                if (subject->HasLight()) { options.push_back(TimelineProperty::LightIntensity); options.push_back(TimelineProperty::LightColor); }
                options.push_back(TimelineProperty::Sound);
                options.push_back(TimelineProperty::Event);

                for (TimelineProperty property : options)
                {
                    if (VertexContextMenu::Item((who + ": " + Eval::PropertyName(property)).c_str(), VxIcon::Plus))
                    {
                        RecordUndo("Nova trilha");
                        Vertex::TimelineTrack& track = timeline.GetOrAddTrack(target, property);
                        Vertex::Vector3 value(1.0f, 0.0f, 0.0f);
                        if (Eval::Kind(property) != TimelineValueKind::Trigger && Eval::Read(scene, subject, property, value))
                            track.SetKey(timelineView.time, value, std::string(), property == TimelineProperty::Active ? Vertex::Ease::Step : Vertex::Ease::Smooth);
                        else if (property == TimelineProperty::Event)
                            track.SetKey(timelineView.time, value, "Evento");
                        else if (property == TimelineProperty::Sound)
                            track.SetKey(timelineView.time, value, "");
                        timelineView.selectedRow = static_cast<int>(&track - timeline.tracks.data());
                        timelineView.selectedKey = 0;
                    }
                }

                VertexLayout::Separator();
                for (TimelineProperty property : { TimelineProperty::CameraPosition, TimelineProperty::CameraRotation, TimelineProperty::CameraFov })
                {
                    if (VertexContextMenu::Item(Eval::PropertyName(property), VxIcon::Camera))
                    {
                        RecordUndo("Nova trilha");
                        Vertex::TimelineTrack& track = timeline.GetOrAddTrack("", property);
                        Vertex::Vector3 value;
                        Eval::Read(scene, nullptr, property, value);
                        if (property == TimelineProperty::CameraPosition) value = editorCamera.GetPosition();
                        if (property == TimelineProperty::CameraRotation) value = editorCamera.GetRotation() * (180.0f / 3.14159265f);
                        track.SetKey(timelineView.time, value);
                        timelineView.selectedRow = static_cast<int>(&track - timeline.tracks.data());
                        timelineView.selectedKey = 0;
                    }
                }
                VertexContextMenu::End();
            }

            VertexLayout::Spacing(4.0f);

            if (VertexProperty::Begin("##linhaConfig", 110.0f))
            {
                if (timelineNameFor != owner->GetId() || timelineNameIndex != timelineIndex)
                {
                    std::snprintf(timelineNameBuffer, sizeof(timelineNameBuffer), "%s", timeline.name.c_str());
                    timelineNameFor = owner->GetId();
                    timelineNameIndex = timelineIndex;
                }

                if (VertexProperty::Text("Nome", timelineNameBuffer, sizeof(timelineNameBuffer), "Usado em Reações, blocos e Lua (o:PlayTimeline(\"nome\"))").changed &&
                    timelineNameBuffer[0] != '\0')
                {
                    timeline.name = timelineNameBuffer;
                }

                if (VertexProperty::Float("Duração", timeline.length, 0.05f, 0.05f, 600.0f, "%.2f s").changed) timelineFitPending = true;
                VertexProperty::Bool("Repetir", timeline.loop, "Volta ao começo quando termina (elevador, luz piscando)");
                VertexProperty::Bool("Tocar ao começar", timeline.playOnStart, "Começa sozinha quando o jogo começa");
                VertexProperty::Float("Velocidade", timeline.speed, 0.01f, 0.05f, 10.0f, "%.2fx");

                // Quadro escolhido
                const int row = timelineView.selectedRow;
                const int keyIndex = timelineView.selectedKey;

                if (row >= 0 && row < static_cast<int>(timeline.tracks.size()))
                {
                    Vertex::TimelineTrack& track = timeline.tracks[static_cast<size_t>(row)];
                    VertexProperty::End();
                    VertexLayout::Separator();
                    VertexLayout::Text((std::string(Eval::PropertyName(track.property)) +
                                        (Eval::IsCamera(track.property) ? "" : " de " + (track.target.empty() ? std::string(owner->GetName()) : track.target)))
                                           .c_str());

                    if (keyIndex >= 0 && keyIndex < static_cast<int>(track.keys.size()) && VertexProperty::Begin("##quadro", 110.0f))
                    {
                        Vertex::TimelineKey key = track.keys[static_cast<size_t>(keyIndex)];
                        bool changed = false;
                        changed |= VertexProperty::Float("Hora", key.time, 0.01f, 0.0f, timeline.length, "%.2f s").changed;

                        switch (Eval::Kind(track.property))
                        {
                        case TimelineValueKind::Vector:
                            changed |= VertexProperty::Vec3("Valor", &key.value.x, track.property == TimelineProperty::Rotation ||
                                                                                       track.property == TimelineProperty::CameraRotation ? 1.0f : 0.05f).changed;
                            break;
                        case TimelineValueKind::Number:
                            changed |= VertexProperty::Float("Valor", key.value.x, 0.05f, 0.0f, 0.0f).changed;
                            break;
                        case TimelineValueKind::Color:
                            changed |= VertexProperty::Color("Cor", &key.value.x).changed;
                            break;
                        case TimelineValueKind::Toggle:
                        {
                            bool on = key.value.x > 0.5f;
                            if (VertexProperty::Bool("Ligado", on).changed) { key.value.x = on ? 1.0f : 0.0f; changed = true; }
                            break;
                        }
                        case TimelineValueKind::Trigger:
                            if (track.property == TimelineProperty::Sound)
                            {
                                auto accept = [](const std::string& path) { return VertexAssetBrowser::Classify(path, false) == VxAssetType::Sound; };
                                changed |= VertexProperty::Asset("Som", key.text, accept, VxIcon::Sound, "(arraste do Navegador)").changed;
                                if (key.value.x <= 0.0f) key.value.x = 1.0f;
                                changed |= VertexProperty::Slider("Volume", key.value.x, 0.0f, 1.0f).changed;
                            }
                            else
                            {
                                static char eventBuffer[96];
                                static std::string eventFor;
                                const std::string id = std::to_string(owner->GetId()) + ":" + std::to_string(row) + ":" + std::to_string(keyIndex);
                                if (eventFor != id) { std::snprintf(eventBuffer, sizeof(eventBuffer), "%s", key.text.c_str()); eventFor = id; }
                                if (VertexProperty::Text("Evento", eventBuffer, sizeof(eventBuffer),
                                                         "Avisado pelo dono: uma Reação \"Quando acontecer\" ouve este nome").changed)
                                {
                                    key.text = eventBuffer;
                                    changed = true;
                                }
                            }
                            break;
                        }

                        if (Eval::Kind(track.property) != TimelineValueKind::Trigger && Eval::Kind(track.property) != TimelineValueKind::Toggle)
                        {
                            const char* eases[static_cast<int>(Vertex::Ease::Count)];
                            for (int e = 0; e < static_cast<int>(Vertex::Ease::Count); ++e) eases[e] = Vertex::Easing::Name(static_cast<Vertex::Ease>(e));
                            int ease = static_cast<int>(key.ease);
                            if (VertexProperty::Enum("Até o próximo", ease, eases, static_cast<int>(Vertex::Ease::Count),
                                                     "Como o valor anda deste quadro até o próximo").changed)
                            {
                                key.ease = static_cast<Vertex::Ease>(ease);
                                changed = true;
                            }
                        }

                        if (changed)
                        {
                            if (static_cast<double>(SDL_GetTicks()) / 1000.0 - timelineUndoTime > 0.8)
                            {
                                RecordUndo("Editar quadro");
                                timelineUndoTime = static_cast<double>(SDL_GetTicks()) / 1000.0;
                            }
                            key.time = std::clamp(key.time, 0.0f, timeline.length);
                            track.keys[static_cast<size_t>(keyIndex)] = key;
                            track.Sort();
                            for (size_t k = 0; k < track.keys.size(); ++k)
                                if (track.keys[k] == key) timelineView.selectedKey = static_cast<int>(k);
                            StartTimelinePreview();
                        }

                        VertexProperty::End();

                        if (Eval::Kind(track.property) != TimelineValueKind::Trigger)
                        {
                            const bool camera = Eval::IsCamera(track.property) && track.property != TimelineProperty::CameraFov;
                            if (VertexButton(camera ? "Usar a vista do editor" : "Usar valor atual", VxButtonStyle::Ghost, camera ? VxIcon::Camera : VxIcon::Check))
                            {
                                RecordUndo("Valor do quadro");
                                Vertex::Vector3 value = track.keys[static_cast<size_t>(keyIndex)].value;
                                if (track.property == TimelineProperty::CameraPosition) value = editorCamera.GetPosition();
                                else if (track.property == TimelineProperty::CameraRotation) value = editorCamera.GetRotation() * (180.0f / 3.14159265f);
                                else Eval::Read(scene, Eval::IsCamera(track.property) ? nullptr : Eval::ResolveTarget(scene, *owner, track.target), track.property, value);
                                track.keys[static_cast<size_t>(keyIndex)].value = value;
                            }
                            VertexLayout::Tooltip(camera ? "Posicione a vista do editor e aperte: a câmera do jogo vai estar ali nesta hora"
                                                         : "Copia o valor que o objeto tem agora na cena");
                        }

                        if (VertexButton("Apagar quadro", VxButtonStyle::Danger, VxIcon::Trash))
                        {
                            RecordUndo("Apagar quadro");
                            track.keys.erase(track.keys.begin() + timelineView.selectedKey);
                            timelineView.selectedKey = -1;
                        }
                    }
                    else
                    {
                        VertexLayout::Text("Duplo clique na linha: novo quadro. Botão direito: opções.", true);
                    }
                }
                else
                {
                    VertexProperty::End();
                    VertexLayout::Spacing(4.0f);
                    VertexLayout::TextWrapped("Gravar: leve a agulha e mexa nos objetos. Arraste os losangos para mudar a hora. "
                                              "Roda do mouse: zoom; Shift+roda: andar.", true);
                }
            }
        }
        VertexLayout::EndChild();

        PanelEnd("Timeline");
    }
}
