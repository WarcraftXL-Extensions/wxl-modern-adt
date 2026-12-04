// SPDX-License-Identifier: GPL-3.0-or-later
// The maps' frontiers from the server's boundary file (see FogWallFrontier.hpp), read by fog/Json.hpp.

#include "fog/FogWallFrontier.hpp"
#include "fog/Json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <memory>
#include <tuple>

namespace wxl_modern_adt::fog::wall
{
    namespace
    {
        using json::Reader;
        using json::Value;

        bool Number(const Value* v, double& out)
        {
            if (!v || v->kind != Value::Number)
                return false;
            out = v->number;
            return true;
        }

        bool Point(const Value* v, float& x, float& y)
        {
            double a = 0.0, b = 0.0;
            if (!v || v->kind != Value::Array || v->items.size() < 2 || !Number(&v->items[0], a) || !Number(&v->items[1], b))
                return false;
            x = static_cast<float>(a), y = static_cast<float>(b);
            return true;
        }
    }

    bool ParseBoundary(std::string_view text, std::vector<MapFrontier>& out, std::string& error)
    {
        out.clear();
        Reader reader(text);
        Value root;
        if (!reader.Parse(root)) {
            error = reader.error;
            return false;
        }
        double version = 0.0;
        if (root.kind != Value::Object || !Number(root.Get("version"), version) || version != 1.0) {
            error = "not a boundary file of version 1";
            return false;
        }
        const Value* maps = root.Get("maps");
        if (!maps || maps->kind != Value::Array) {
            error = "no \"maps\" array";
            return false;
        }
        std::vector<MapFrontier> read;
        for (const Value& m : maps->items) {
            double id = 0.0;
            const Value* shapes = m.Get("shapes");
            if (m.kind != Value::Object || !Number(m.Get("map"), id) || !shapes || shapes->kind != Value::Array) {
                error = "a map without \"map\" or \"shapes\"";
                return false;
            }
            MapFrontier f;
            f.mapId = static_cast<int32_t>(id);
            for (const Value& s : shapes->items) {
                const Value* kind = s.Get("shape");
                MapFrontier::Note note;
                double value = 0.0;
                if (Number(s.Get("id"), value))
                    note.id = static_cast<int32_t>(value);
                if (Number(s.Get("fade_radius"), value))
                    note.fadeRadius = static_cast<float>(value);
                if (Number(s.Get("teleport_margin"), value))
                    note.teleportMargin = static_cast<float>(value);
                if (Number(s.Get("source_light"), value))
                    note.sourceLight = static_cast<uint32_t>(value);
                if (kind && kind->kind == Value::String && kind->text == "circle") {
                    Circle c;
                    double radius = 0.0;
                    if (!Point(s.Get("center"), c.x, c.y) || !Number(s.Get("radius"), radius) || !(radius > 0.0)) {
                        error = "map " + std::to_string(f.mapId) + ": a circle without its \"center\" or \"radius\"";
                        return false;
                    }
                    c.radius = static_cast<float>(radius);
                    f.shape.circles.push_back(c);
                } else if (kind && kind->kind == Value::String && kind->text == "polygon") {
                    const Value* points = s.Get("points");
                    Polygon p;
                    if (points && points->kind == Value::Array)
                        for (const Value& q : points->items) {
                            float x = 0.0f, y = 0.0f;
                            if (!Point(&q, x, y)) {
                                error = "map " + std::to_string(f.mapId) + ": a polygon's point is not [x, y]";
                                return false;
                            }
                            p.points.push_back({x, y});
                        }
                    if (p.points.size() < 3) {
                        error = "map " + std::to_string(f.mapId) + ": a polygon of fewer than 3 points";
                        return false;
                    }
                    f.shape.polygons.push_back(std::move(p));
                } else {
                    error = "map " + std::to_string(f.mapId) + ": a shape neither \"circle\" nor \"polygon\"";
                    return false;
                }
                f.notes.push_back(note);
            }
            read.push_back(std::move(f));
        }
        out = std::move(read);
        return true;
    }
}
