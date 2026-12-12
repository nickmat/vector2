#pragma once

#include "Document.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace vector2 {

class DrawingState {
public:
    const Document& GetDocument() const { return document_; }
    const std::optional<Point>& LastPoint() const { return lastPoint_; }
    const std::optional<Point>& PendingPoint() const { return pendingPoint_; }
    const std::vector<Point>& PendingPolyline() const { return pendingPolyline_; }
    bool CanUndo() const { return cursor_ > 0; }
    bool CanRedo() const { return cursor_ < history_.size(); }
    bool IsModified() const { return !savedCursor_ || *savedCursor_ != cursor_; }

    void Reset(Document document = {}) {
        document_ = std::move(document);
        history_.clear();
        cursor_ = 0;
        savedCursor_ = 0;
        lastPoint_.reset();
        Cancel();
    }

    void MarkSaved() { savedCursor_ = cursor_; }
    void Cancel() { pendingPoint_.reset(); pendingPolyline_.clear(); }

    bool ConfirmPoint(Point point) {
        if (!pendingPoint_) {
            pendingPoint_ = point;
            lastPoint_ = point;
            return true;
        }
        if (std::hypot(point.x - pendingPoint_->x, point.y - pendingPoint_->y) < 1e-9) {
            return false;
        }
        if (savedCursor_ && *savedCursor_ > cursor_) savedCursor_.reset();
        history_.resize(cursor_);
        Line line{*pendingPoint_, point};
        history_.push_back(line);
        document_.lines.push_back(line);
        ++cursor_;
        pendingPoint_.reset();
        lastPoint_ = point;
        return true;
    }

    bool ConfirmPolylinePoint(Point point) {
        if (!pendingPolyline_.empty() &&
            std::hypot(point.x - pendingPolyline_.back().x, point.y - pendingPolyline_.back().y) < 1e-9)
            return false;
        pendingPolyline_.push_back(point);
        lastPoint_ = point;
        return true;
    }

    bool FinishPolyline() {
        if (pendingPolyline_.size() < 2) return false;
        if (savedCursor_ && *savedCursor_ > cursor_) savedCursor_.reset();
        history_.resize(cursor_);
        Polyline polyline{std::move(pendingPolyline_)};
        history_.push_back(polyline);
        document_.polylines.push_back(std::move(polyline));
        ++cursor_;
        pendingPolyline_.clear();
        return true;
    }

    void Undo() {
        Cancel();
        if (CanUndo()) {
            --cursor_;
            if (std::holds_alternative<Line>(history_[cursor_])) document_.lines.pop_back();
            else document_.polylines.pop_back();
        }
    }

    void Redo() {
        Cancel();
        if (CanRedo()) {
            const auto& edit = history_[cursor_];
            if (const auto* line = std::get_if<Line>(&edit)) document_.lines.push_back(*line);
            else document_.polylines.push_back(std::get<Polyline>(edit));
            ++cursor_;
        }
    }

private:
    Document document_;
    std::vector<std::variant<Line, Polyline>> history_;
    std::size_t cursor_ = 0;
    std::optional<std::size_t> savedCursor_ = 0;
    std::optional<Point> lastPoint_;
    std::optional<Point> pendingPoint_;
    std::vector<Point> pendingPolyline_;
};

}
