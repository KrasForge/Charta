#pragma once

#include "game/DungeonGame.h"
#include "game/Solver.h"

#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace IKore::game {

using EditorCell = std::pair<int, int>;

struct EditorState {
    float cellWorld = 2.0f;
    std::set<EditorCell> walls;
    std::map<EditorCell, std::string> objects;

    bool operator==(const EditorState& rhs) const {
        return cellWorld == rhs.cellWorld && walls == rhs.walls && objects == rhs.objects;
    }
};

class LevelEditor {
public:
    LevelEditor() = default;

    const EditorState& state() const { return current_; }
    float cellWorld() const { return current_.cellWorld; }

    void setCellWorld(float width) {
        if (width == current_.cellWorld) return;
        recordUndo();
        current_.cellWorld = width;
    }

    bool placeWall(int gx, int gz) {
        const EditorCell cell{gx, gz};
        if (current_.walls.count(cell) != 0) return false;
        recordUndo();
        current_.walls.insert(cell);
        current_.objects.erase(cell);
        return true;
    }

    bool eraseWall(int gx, int gz) {
        const EditorCell cell{gx, gz};
        if (current_.walls.count(cell) == 0) return false;
        recordUndo();
        current_.walls.erase(cell);
        return true;
    }

    bool placeObject(int gx, int gz, const std::string& type) {
        const EditorCell cell{gx, gz};
        const auto it = current_.objects.find(cell);
        if (it != current_.objects.end() && it->second == type && current_.walls.count(cell) == 0) {
            return false;
        }
        recordUndo();
        current_.objects[cell] = type;
        current_.walls.erase(cell);
        return true;
    }

    bool eraseObject(int gx, int gz) {
        const EditorCell cell{gx, gz};
        if (current_.objects.count(cell) == 0) return false;
        recordUndo();
        current_.objects.erase(cell);
        return true;
    }

    void clear() {
        if (current_.walls.empty() && current_.objects.empty()) return;
        recordUndo();
        current_.walls.clear();
        current_.objects.clear();
    }

    bool canUndo() const { return !undoStack_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }

    bool undo() {
        if (undoStack_.empty()) return false;
        redoStack_.push_back(std::move(current_));
        current_ = std::move(undoStack_.back());
        undoStack_.pop_back();
        return true;
    }

    bool redo() {
        if (redoStack_.empty()) return false;
        undoStack_.push_back(std::move(current_));
        current_ = std::move(redoStack_.back());
        redoStack_.pop_back();
        return true;
    }

    ecs::Vec3 cellCenter(int gx, int gz) const {
        return {static_cast<float>(gx) * current_.cellWorld, 0.0f, static_cast<float>(gz) * current_.cellWorld};
    }

    SceneDescription scene() const {
        SceneDescription desc;
        const float step = current_.cellWorld;
        desc.wallBoxes.reserve(current_.walls.size());
        for (const auto& [gx, gz] : current_.walls) {
            desc.wallBoxes.push_back({{gx * step, kWallHeight * 0.5f, gz * step}, {step, kWallHeight, step}, 0.0f});
        }
        desc.spawns.reserve(current_.objects.size());
        for (const auto& [cell, kind] : current_.objects) {
            desc.spawns.push_back({kind, cellCenter(cell.first, cell.second), 0.0f});
        }
        return desc;
    }

    DungeonGame game() const { return loadGame(scene()); }
    SolveResult fairness(const SolveOptions& opt = {}) const { return solve(game(), opt); }

    std::string serialize() const {
        std::ostringstream oss;
        oss << "leveleditor 1\ncell " << current_.cellWorld << '\n';
        for (const auto& [gx, gz] : current_.walls) oss << "wall " << gx << ' ' << gz << '\n';
        for (const auto& [cell, kind] : current_.objects) {
            oss << "obj " << cell.first << ' ' << cell.second << ' ' << kind << '\n';
        }
        return oss.str();
    }

    bool load(const std::string& text) {
        EditorState next;
        std::istringstream iss(text);
        std::string cmd;
        while (iss >> cmd) {
            if (cmd == "leveleditor") {
                std::string ver;
                iss >> ver;
            } else if (cmd == "cell") {
                iss >> next.cellWorld;
            } else if (cmd == "wall") {
                int x = 0, z = 0;
                iss >> x >> z;
                next.walls.insert({x, z});
            } else if (cmd == "obj") {
                int x = 0, z = 0;
                std::string kind;
                iss >> x >> z >> kind;
                if (!kind.empty()) next.objects[{x, z}] = std::move(kind);
            }
        }
        recordUndo();
        current_ = std::move(next);
        return true;
    }

    static LevelEditor deserialize(const std::string& text) {
        LevelEditor ed;
        ed.load(text);
        ed.undoStack_.clear();
        ed.redoStack_.clear();
        return ed;
    }

private:
    static constexpr float kWallHeight = 3.0f;

    void recordUndo() {
        undoStack_.push_back(current_);
        redoStack_.clear();
    }

    EditorState current_;
    std::vector<EditorState> undoStack_;
    std::vector<EditorState> redoStack_;
};

} // namespace IKore::game
