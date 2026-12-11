#pragma once

#include "Document.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace vector2 {

class DrawingState {
public:
    const Document& GetDocument() const { return document_; }
    const std::optional<Point>& LastPoint() const { return lastPoint_; }
    const std::optional<Point>& PendingPoint() const { return pendingPoint_; }
    bool CanUndo() const { return cursor_ > 0; }
    bool CanRedo() const { return cursor_ < history_.size(); }
    bool IsModified() const { return !savedCursor_ || *savedCursor_ != cursor_; }

    void Reset(Document document = {}) {
        document_ = std::move(document);
        history_.clear();
        cursor_ = 0;
        savedCursor_ = 0;
        lastPoint_.reset();
        pendingPoint_.reset();
    }

    void MarkSaved() { savedCursor_ = cursor_; }
    void Cancel() { pendingPoint_.reset(); }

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

    void Undo() {
        Cancel();
        if (CanUndo()) {
            document_.lines.pop_back();
            --cursor_;
        }
    }

    void Redo() {
        Cancel();
        if (CanRedo()) {
            document_.lines.push_back(history_[cursor_]);
            ++cursor_;
        }
    }

private:
    Document document_;
    std::vector<Line> history_;
    std::size_t cursor_ = 0;
    std::optional<std::size_t> savedCursor_ = 0;
    std::optional<Point> lastPoint_;
    std::optional<Point> pendingPoint_;
};

}
