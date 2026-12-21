#pragma once

#include "Document.h"
#include "BreakGeometry.h"
#include "Properties.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace vector2 {

enum class MoveStage { BoxFirst, BoxSecond, From, To };
enum class MoveResult { Accepted, Rejected, EmptySelection, Done };
enum class CopyResult { Done, HiddenLayer, InvalidGeometry, NotReady };
enum class RotateResult { Done, HiddenLayer, NoChange, InvalidGeometry, NotReady };
enum class GroupResult { Done, NotEnoughElements, NoGroups, HiddenTarget, TooDeep, ContainsSymbol, InvalidSymbol, DuplicateReference };
enum class DeleteResult { Done, HiddenLayer, EmptySelection };
enum class BreakResult { Done, HiddenLayer, NoIntersection, InvalidLine, InvalidGeometry, NotReady };
enum class PropertiesResult { Done, HiddenLayer, NoChange, Invalid, NotReady };

class DrawingState {
public:
    const Document& GetDocument() const { return document_; }
    const std::optional<Point>& LastPoint() const { return lastPoint_; }
    bool SetLastPoint(Point point) {
        if (!FinitePoint(point)) return false;
        lastPoint_ = point;
        return true;
    }
    const std::optional<Point>& PendingPoint() const { return pendingPoint_; }
    const std::optional<Point>& PendingArcSecond() const { return pendingArcSecond_; }
    const std::vector<Point>& PendingPolyline() const { return pendingPolyline_; }
    const std::optional<Text>& PendingText() const { return pendingText_; }
    bool CanUndo() const { return cursor_ > 0; }
    bool CanRedo() const { return cursor_ < history_.size(); }
    bool IsModified() const { return !savedCursor_ || *savedCursor_ != cursor_; }

    std::size_t ActiveLayer() const { return activeLayer_; }
    // The layer that the next element, or the element being drawn, belongs to.
    std::size_t DrawingLayer() const { return Drawing() ? pendingLayer_ : activeLayer_; }
    bool DrawingLayerHidden() const { return !document_.layers[DrawingLayer()].visible; }

    void Reset(Document document = {}) {
        document_ = std::move(document);
        history_.clear();
        cursor_ = 0;
        savedCursor_ = 0;
        activeLayer_ = 0;
        lastPoint_.reset();
        Cancel();
    }

    void MarkSaved() { savedCursor_ = cursor_; }
    void Cancel() { pendingPoint_.reset(); pendingArcSecond_.reset(); pendingPolyline_.clear(); pendingText_.reset(); ResetMove(); }

    MoveStage GetMoveStage() const {
        if (selectionComplete_) return moveFrom_ ? MoveStage::To : MoveStage::From;
        return boxStart_ ? MoveStage::BoxSecond : MoveStage::BoxFirst;
    }
    const std::optional<Point>& BoxStart() const { return boxStart_; }
    const std::optional<Point>& BoxEnd() const { return boxEnd_; }
    const std::optional<Point>& MoveFrom() const { return moveFrom_; }
    const std::optional<Point>& ScaleBase() const { return scaleBase_; }

    bool SelectTouch(Point point, double tolerance, bool pointsOnly = false, bool breakOnly = false) {
        if (selectionComplete_ || !FinitePoint(point) || !std::isfinite(tolerance) || tolerance < 0) return false;
        std::vector<std::size_t> hits;
        std::size_t index = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                const std::size_t first = index;
                ForEachPoint(element, [&](const Point& p) {
                    if (pointsOnly && layer.visible && std::hypot(p.x - point.x, p.y - point.y) <= tolerance)
                        hits.push_back(index);
                    ++index;
                });
                if (!pointsOnly && (!breakOnly || Breakable(element)) && layer.visible && HitTest(element, point, tolerance))
                    for (std::size_t i = first; i < index; ++i) hits.push_back(i);
            }
        }
        if (hits.empty()) return false;
        AddToSelection(hits);
        boxStart_.reset();
        boxEnd_.reset();
        return true;
    }

    bool FinishSelection() {
        if (selectionComplete_ || boxStart_ || selected_.empty()) return false;
        selectionComplete_ = true;
        return true;
    }

    struct SelectionCheckpoint {
        std::vector<std::size_t> indices;
        std::optional<Point> lastPoint;
    };

    SelectionCheckpoint SaveSelection() const { return {selected_, lastPoint_}; }

    bool FinishSelectionFromCheckpoint(SelectionCheckpoint checkpoint) {
        ResetMove();
        selected_ = std::move(checkpoint.indices);
        lastPoint_ = checkpoint.lastPoint;
        return FinishSelection();
    }

    bool FinishSelectionWithoutBox() {
        if (selectionComplete_) return false;
        boxStart_.reset();
        boxEnd_.reset();
        return FinishSelection();
    }

    // Lines use their points; circles use their circumference for box selection.
    // The selection is fixed when the box is completed, so later visibility changes don't alter it.
    MoveResult MoveClick(Point p, bool pointsOnly = false, bool breakOnly = false) {
        switch (GetMoveStage()) {
        case MoveStage::BoxFirst:
            boxStart_ = p;
            lastPoint_ = p;
            return MoveResult::Accepted;
        case MoveStage::BoxSecond:
            if (std::abs(p.x - boxStart_->x) < 1e-9 || std::abs(p.y - boxStart_->y) < 1e-9)
                return MoveResult::Rejected;
            boxEnd_ = p;
            lastPoint_ = p;
            AddToSelection(ComputeSelection(*boxStart_, p, pointsOnly, breakOnly));
            if (selected_.empty()) {
                ResetMove();
                return MoveResult::EmptySelection;
            }
            selectionComplete_ = true;
            return MoveResult::Accepted;
        case MoveStage::From:
            moveFrom_ = p;
            lastPoint_ = p;
            return MoveResult::Accepted;
        case MoveStage::To: {
            const Point delta{p.x - moveFrom_->x, p.y - moveFrom_->y};
            if (std::hypot(delta.x, delta.y) < 1e-9) return MoveResult::Rejected;
            Edit edit{Edit::Kind::MovePoints};
            edit.indices = selected_;
            std::size_t k = 0;
            ForEachDocPoint(document_, [&](std::size_t i, const Point& point) {
                if (k < selected_.size() && selected_[k] == i) {
                    edit.before.push_back(point);
                    edit.after.push_back({point.x + delta.x, point.y + delta.y});
                    ++k;
                }
            });
            lastPoint_ = p;
            Push(std::move(edit));
            return MoveResult::Done;
        }
        }
        return MoveResult::Rejected;
    }

    BreakResult BreakTo(Point point) {
        if (GetMoveStage() != MoveStage::To || selected_.empty()) return BreakResult::NotReady;
        const auto line = MakeBreakLine(*moveFrom_, point);
        if (!line) return BreakResult::InvalidLine;
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t index = 0;
        bool hidden = false;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            edit.beforeLayers.push_back(document_.layers[layer].elements);
            for (const auto& element : document_.layers[layer].elements) {
                const bool selected = ElementSelected(element, index);
                std::vector<Element> pieces;
                const auto result = selected ? BreakElementGeometry(element, *line, pieces) : BreakGeometryResult::Unchanged;
                if (result == BreakGeometryResult::Invalid) return BreakResult::InvalidGeometry;
                if (result == BreakGeometryResult::Broken) {
                    edit.affectedLayers.push_back(layer);
                    hidden = hidden || !document_.layers[layer].visible;
                    for (auto& piece : pieces) edit.afterLayers[layer].push_back(std::move(piece));
                } else edit.afterLayers[layer].push_back(element);
            }
        }
        if (edit.affectedLayers.empty()) {
            lastPoint_ = point;
            Cancel();
            return BreakResult::NoIntersection;
        }
        lastPoint_ = point;
        Push(std::move(edit));
        return hidden ? BreakResult::HiddenLayer : BreakResult::Done;
    }

    RotateResult StretchTo(Point point) {
        if (GetMoveStage() != MoveStage::To || selected_.empty()) return RotateResult::NotReady;
        const Point delta{point.x - moveFrom_->x, point.y - moveFrom_->y};
        if (!FinitePoint(point) || !FinitePoint(delta)) return RotateResult::InvalidGeometry;
        if (std::hypot(delta.x, delta.y) < 1e-9) return RotateResult::NoChange;
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t index = 0;
        bool hidden = false;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            const auto& elements = document_.layers[layer].elements;
            edit.beforeLayers.push_back(elements);
            for (const auto& element : elements) {
                Element stretched = element;
                const bool changed = StretchElement(stretched, index, delta);
                if (changed) {
                    if (!ValidElement(stretched)) return RotateResult::InvalidGeometry;
                    edit.affectedLayers.push_back(layer);
                    hidden = hidden || !document_.layers[layer].visible;
                }
                edit.afterLayers[layer].push_back(std::move(stretched));
            }
        }
        if (edit.affectedLayers.empty()) return RotateResult::NotReady;
        lastPoint_ = point;
        Push(std::move(edit));
        return hidden ? RotateResult::HiddenLayer : RotateResult::Done;
    }

    CopyResult CopyTo(Point point) {
        if (GetMoveStage() != MoveStage::To || selected_.empty()) return CopyResult::NotReady;
        const Point delta{point.x - moveFrom_->x, point.y - moveFrom_->y};
        if (!FinitePoint(point) || !FinitePoint(delta)) return CopyResult::InvalidGeometry;
        return CopySelection(point, [&](Element& copy) {
            ForEachPoint(copy, [&](Point& p) { p.x += delta.x; p.y += delta.y; });
        });
    }

    CopyResult MirrorTo(Point point) {
        if (GetMoveStage() != MoveStage::To || selected_.empty()) return CopyResult::NotReady;
        double a, b;
        if (!MirrorMatrix(*moveFrom_, point, a, b)) return CopyResult::InvalidGeometry;
        return CopySelection(point, [&](Element& copy) { MirrorElement(copy, *moveFrom_, a, b); });
    }

    bool SetScaleBase(Point point) {
        if (GetMoveStage() != MoveStage::To || scaleBase_ || !FinitePoint(point)) return false;
        const double distance = std::hypot(point.x - moveFrom_->x, point.y - moveFrom_->y);
        if (!std::isfinite(distance) || distance < 1e-9) return false;
        scaleBase_ = point;
        lastPoint_ = point;
        return true;
    }

    RotateResult ScaleTo(Point point) {
        if (GetMoveStage() != MoveStage::To || !scaleBase_ || selected_.empty()) return RotateResult::NotReady;
        const auto factor = ScaleFactor(point);
        if (!factor) return RotateResult::InvalidGeometry;
        if (*factor == 1) {
            lastPoint_ = point;
            Cancel();
            return RotateResult::NoChange;
        }
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t index = 0;
        bool hidden = false;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            const auto& elements = document_.layers[layer].elements;
            edit.beforeLayers.push_back(elements);
            for (const auto& element : elements) {
                Element scaled = element;
                if (ElementSelected(element, index)) {
                    ScaleElement(scaled, *moveFrom_, *factor);
                    if (!ValidElement(scaled)) return RotateResult::InvalidGeometry;
                    edit.affectedLayers.push_back(layer);
                    hidden = hidden || !document_.layers[layer].visible;
                }
                edit.afterLayers[layer].push_back(std::move(scaled));
            }
        }
        if (edit.affectedLayers.empty()) return RotateResult::NotReady;
        lastPoint_ = point;
        Push(std::move(edit));
        return hidden ? RotateResult::HiddenLayer : RotateResult::Done;
    }

    RotateResult RotateTo(Point point) {
        if (GetMoveStage() != MoveStage::To || selected_.empty()) return RotateResult::NotReady;
        const Point centre = *moveFrom_;
        const double dx = point.x - centre.x, dy = point.y - centre.y;
        if (!FinitePoint(point) || !FinitePoint(centre) || !std::isfinite(dx) || !std::isfinite(dy) ||
            std::hypot(dx, dy) < 1e-9) return RotateResult::InvalidGeometry;
        const double angle = std::atan2(dy, dx);
        if (angle == 0) {
            lastPoint_ = point;
            Cancel();
            return RotateResult::NoChange;
        }
        const double c = std::cos(angle), s = std::sin(angle);
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t index = 0;
        bool hidden = false;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            const auto& elements = document_.layers[layer].elements;
            edit.beforeLayers.push_back(elements);
            for (const auto& element : elements) {
                Element rotated = element;
                if (ElementSelected(element, index)) {
                    RotateElement(rotated, centre, c, s, angle);
                    if (!ValidElement(rotated)) return RotateResult::InvalidGeometry;
                    edit.affectedLayers.push_back(layer);
                    hidden = hidden || !document_.layers[layer].visible;
                }
                edit.afterLayers[layer].push_back(std::move(rotated));
            }
        }
        if (edit.affectedLayers.empty()) return RotateResult::NotReady;
        lastPoint_ = point;
        Push(std::move(edit));
        return hidden ? RotateResult::HiddenLayer : RotateResult::Done;
    }

    bool ElementSelected(const Element& element, std::size_t& pointIndex) const {
        const auto first = pointIndex;
        ForEachPoint(element, [&](const Point&) { ++pointIndex; });
        const auto found = std::lower_bound(selected_.begin(), selected_.end(), first);
        return found != selected_.end() && *found < pointIndex;
    }

    std::vector<PropertyItem> SelectedProperties() const {
        std::vector<PropertyItem> items;
        if (!selectionComplete_) return items;
        std::size_t pointIndex = 0;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            const auto& current = document_.layers[layer];
            for (std::size_t index = 0; index < current.elements.size(); ++index) {
                const auto& element = current.elements[index];
                if (ElementSelected(element, pointIndex)) items.push_back({layer, index, current.name, element});
            }
        }
        return items;
    }

    PropertiesResult ApplyProperties(const std::vector<PropertyItem>& items) {
        const auto selected = SelectedProperties();
        if (selected.empty() || selected.size() != items.size()) return PropertiesResult::NotReady;
        Edit edit{Edit::Kind::ReplaceElements};
        for (const auto& layer : document_.layers) edit.beforeLayers.push_back(layer.elements);
        edit.afterLayers = edit.beforeLayers;
        bool changed = false, hidden = false;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& before = selected[i];
            const auto& after = items[i];
            if (before.layer != after.layer || before.index != after.index ||
                !SameStructure(before.element, after.element) || !ValidElement(after.element)) return PropertiesResult::Invalid;
            if (SameElement(before.element, after.element)) continue;
            changed = true;
            hidden = hidden || !document_.layers[before.layer].visible;
            edit.affectedLayers.push_back(before.layer);
            edit.afterLayers[before.layer][before.index] = after.element;
        }
        if (!changed) return PropertiesResult::NoChange;
        std::vector<int> references;
        for (const auto& layer : edit.afterLayers)
            for (const auto& element : layer)
                if (const auto* group = As<Group>(element); group && group->symbol) {
                    const int ref = group->symbol->reference;
                    if (std::find(references.begin(), references.end(), ref) != references.end()) return PropertiesResult::Invalid;
                    references.push_back(ref);
                }
        Push(std::move(edit));
        return hidden ? PropertiesResult::HiddenLayer : PropertiesResult::Done;
    }

    std::vector<Point> SelectedPoints() const {
        std::vector<Point> points;
        std::size_t k = 0;
        ForEachDocPoint(document_, [&](std::size_t i, const Point& point) {
            if (k < selected_.size() && selected_[k] == i) {
                points.push_back(point);
                ++k;
            }
        });
        return points;
    }

    std::vector<Point> VisibleSelectedPoints() const {
        std::vector<Point> points;
        std::size_t index = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                ForEachPoint(element, [&](const Point& point) {
                    if (layer.visible && std::binary_search(selected_.begin(), selected_.end(), index)) points.push_back(point);
                    ++index;
                });
            }
        }
        return points;
    }

    int NextSymbolReference() const {
        std::vector<int> refs;
        for (const auto& layer : document_.layers)
            for (const auto& element : layer.elements)
                if (const auto* group = As<Group>(element); group && group->symbol) refs.push_back(group->symbol->reference);
        std::sort(refs.begin(), refs.end());
        int result = 1;
        for (int ref : refs) {
            if (ref > result) break;
            if (ref == result) {
                if (result == std::numeric_limits<int>::max()) return 0;
                ++result;
            }
        }
        return result;
    }

    GroupResult GroupSelection(std::optional<SymbolInfo> symbol = {}) {
        if (!document_.layers[activeLayer_].visible) return GroupResult::HiddenTarget;
        if (symbol && !ValidSymbolInfo(*symbol)) return GroupResult::InvalidSymbol;
        if (symbol) {
            for (const auto& layer : document_.layers)
                for (const auto& element : layer.elements)
                    if (const auto* group = As<Group>(element); group && group->symbol && group->symbol->reference == symbol->reference)
                        return GroupResult::DuplicateReference;
        }
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        Group group;
        std::size_t pointIndex = 0;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            edit.beforeLayers.push_back(document_.layers[layer].elements);
            for (const auto& element : document_.layers[layer].elements) {
                const bool selected = ElementSelected(element, pointIndex);
                if (selected) {
                    const auto* existing = As<Group>(element);
                    if (existing && existing->symbol) return GroupResult::ContainsSymbol;
                    if (GroupDepth(element) >= 64) return GroupResult::TooDeep;
                    edit.affectedLayers.push_back(layer);
                    group.children.push_back(element);
                } else {
                    edit.afterLayers[layer].push_back(element);
                }
            }
        }
        if (group.children.size() < (symbol ? 1u : 2u)) return GroupResult::NotEnoughElements;
        group.symbol = std::move(symbol);
        edit.affectedLayers.push_back(activeLayer_);
        edit.afterLayers[activeLayer_].push_back(Element{std::move(group)});
        Push(std::move(edit));
        return GroupResult::Done;
    }

    GroupResult UngroupSelection() {
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t pointIndex = 0;
        bool found = false;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            edit.beforeLayers.push_back(document_.layers[layer].elements);
            for (const auto& element : document_.layers[layer].elements) {
                const bool selected = ElementSelected(element, pointIndex);
                const auto* group = As<Group>(element);
                if (selected && group) {
                    edit.affectedLayers.push_back(layer);
                    edit.afterLayers[layer].insert(edit.afterLayers[layer].end(), group->children.begin(), group->children.end());
                    found = true;
                } else {
                    edit.afterLayers[layer].push_back(element);
                }
            }
        }
        if (!found) return GroupResult::NoGroups;
        Push(std::move(edit));
        return GroupResult::Done;
    }

    DeleteResult DeleteSelection() {
        if (!selectionComplete_ || selected_.empty()) return DeleteResult::EmptySelection;
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t pointIndex = 0;
        bool hidden = false;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            edit.beforeLayers.push_back(document_.layers[layer].elements);
            for (const auto& element : document_.layers[layer].elements) {
                if (ElementSelected(element, pointIndex)) {
                    edit.affectedLayers.push_back(layer);
                    hidden = hidden || !document_.layers[layer].visible;
                } else {
                    edit.afterLayers[layer].push_back(element);
                }
            }
        }
        if (edit.affectedLayers.empty()) return DeleteResult::EmptySelection;
        Push(std::move(edit));
        return hidden ? DeleteResult::HiddenLayer : DeleteResult::Done;
    }

    std::vector<Element> StretchedPreview(Point point) const {
        std::vector<Element> result;
        if (!moveFrom_ || !FinitePoint(point)) return result;
        const Point delta{point.x - moveFrom_->x, point.y - moveFrom_->y};
        if (!FinitePoint(delta)) return result;
        std::size_t index = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                Element stretched = element;
                const bool changed = StretchElement(stretched, index, delta);
                if (changed) {
                    if (!ValidElement(stretched)) return {};
                    if (layer.visible) result.push_back(std::move(stretched));
                }
            }
        }
        return result;
    }

    std::vector<Element> ScaledPreview(Point point) const {
        std::vector<Element> result;
        const auto factor = ScaleFactor(point);
        if (!factor) return result;
        std::size_t index = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                const bool selected = ElementSelected(element, index);
                if (!selected || !layer.visible) continue;
                Element scaled = element;
                ScaleElement(scaled, *moveFrom_, *factor);
                if (ValidElement(scaled)) result.push_back(std::move(scaled));
            }
        }
        return result;
    }

    std::vector<Element> MirroredPreview(Point point) const {
        std::vector<Element> result;
        double a, b;
        if (!moveFrom_ || !MirrorMatrix(*moveFrom_, point, a, b)) return result;
        std::size_t index = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                const bool selected = ElementSelected(element, index);
                if (!selected || !layer.visible) continue;
                Element copy = element;
                MirrorElement(copy, *moveFrom_, a, b);
                if (ValidElement(copy)) result.push_back(std::move(copy));
            }
        }
        return result;
    }

    std::vector<Element> RotatedPreview(Point point) const {
        std::vector<Element> result;
        if (!moveFrom_ || !FinitePoint(point)) return result;
        const double dx = point.x - moveFrom_->x, dy = point.y - moveFrom_->y;
        if (!std::isfinite(dx) || !std::isfinite(dy) || std::hypot(dx, dy) < 1e-9) return result;
        const double angle = std::atan2(dy, dx), c = std::cos(angle), s = std::sin(angle);
        std::size_t index = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                const bool selected = ElementSelected(element, index);
                if (!selected || !layer.visible) continue;
                Element rotated = element;
                RotateElement(rotated, *moveFrom_, c, s, angle);
                if (ValidElement(rotated)) result.push_back(std::move(rotated));
            }
        }
        return result;
    }

    // Copies of the visible elements that contain selected points, shown as they would look after the move.
    std::vector<Element> MovedPreview(Point delta) const {
        std::vector<Element> result;
        std::size_t i = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                const std::size_t first = i;
                std::size_t count = 0;
                ForEachPoint(element, [&](const Point&) { ++count; });
                i += count;
                if (!layer.visible) continue;
                const auto low = std::lower_bound(selected_.begin(), selected_.end(), first);
                if (low == selected_.end() || *low >= first + count) continue;
                Element copy = element;
                std::size_t j = first;
                ForEachPoint(copy, [&](Point& point) {
                    if (std::binary_search(selected_.begin(), selected_.end(), j)) {
                        point.x += delta.x;
                        point.y += delta.y;
                    }
                    ++j;
                });
                result.push_back(std::move(copy));
            }
        }
        return result;
    }

    // Active layer and visibility are view state: not undoable and not a modification.
    bool SetActiveLayer(std::size_t index) {
        if (index >= document_.layers.size()) return false;
        activeLayer_ = index;
        return true;
    }

    bool SetLayerVisible(std::size_t index, bool visible) {
        if (index >= document_.layers.size()) return false;
        document_.layers[index].visible = visible;
        return true;
    }

    bool NameInUse(const wxString& name, std::optional<std::size_t> except = {}) const {
        for (std::size_t i = 0; i < document_.layers.size(); ++i)
            if (i != except && document_.layers[i].name == name) return true;
        return false;
    }

    wxString NextLayerName() const {
        for (int n = 1;; ++n) {
            wxString name = wxString::Format("Layer %d", n);
            if (!NameInUse(name)) return name;
        }
    }

    // Layer edits are undoable and discard any unfinished element.
    bool AddLayer(const wxString& name) {
        if (name.empty() || NameInUse(name)) return false;
        Edit edit{Edit::Kind::AddLayer};
        edit.layer = document_.layers.size();
        edit.saved = Layer{name, true, {}};
        Push(std::move(edit));
        activeLayer_ = document_.layers.size() - 1;
        return true;
    }

    bool RemoveLayer(std::size_t index) {
        if (index >= document_.layers.size() || document_.layers.size() < 2) return false;
        Edit edit{Edit::Kind::RemoveLayer};
        edit.layer = index;
        edit.saved = document_.layers[index];
        Push(std::move(edit));
        return true;
    }

    bool RenameLayer(std::size_t index, const wxString& name) {
        if (index >= document_.layers.size() || name.empty() || NameInUse(name, index)) return false;
        if (document_.layers[index].name == name) return true;
        Edit edit{Edit::Kind::RenameLayer};
        edit.layer = index;
        edit.oldName = document_.layers[index].name;
        edit.newName = name;
        Push(std::move(edit));
        return true;
    }

    bool MoveLayer(std::size_t from, std::size_t to) {
        const auto count = document_.layers.size();
        if (from >= count || to >= count) return false;
        if (from == to) return true;
        Edit edit{Edit::Kind::MoveLayer};
        edit.layer = from;
        edit.target = to;
        Push(std::move(edit));
        return true;
    }

    bool BeginText(Text text) {
        if (DrawingLayerHidden() || pendingPoint_ || !FinitePoint(text.position)) return false;
        pendingLayer_ = activeLayer_;
        pendingPoint_ = text.position;
        lastPoint_ = text.position;
        pendingText_ = std::move(text);
        return true;
    }

    bool UpdateText(const Text& text) {
        if (!pendingText_ || text.position.x != pendingText_->position.x || text.position.y != pendingText_->position.y ||
            (!text.content.empty() && !ValidText(text))) return false;
        *pendingText_ = text;
        return true;
    }

    bool FinishText() {
        if (!pendingText_ || DrawingLayerHidden() || !ValidText(*pendingText_)) return false;
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        edit.element = Element{*pendingText_};
        Push(std::move(edit), false);
        return true;
    }

    bool ConfirmPoint(Point point) {
        if (!pendingPoint_) {
            if (DrawingLayerHidden()) return false;
            pendingLayer_ = activeLayer_;
            pendingPoint_ = point;
            lastPoint_ = point;
            return true;
        }
        if (std::hypot(point.x - pendingPoint_->x, point.y - pendingPoint_->y) < 1e-9) {
            return false;
        }
        if (DrawingLayerHidden()) return false;
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        edit.element = Element{Line{*pendingPoint_, point}};
        lastPoint_ = point;
        Push(std::move(edit), false);
        return true;
    }

    bool ConfirmBoxPoint(Point point) {
        if (DrawingLayerHidden() || !FinitePoint(point)) return false;
        if (!pendingPoint_) {
            pendingLayer_ = activeLayer_;
            pendingPoint_ = point;
            lastPoint_ = point;
            return true;
        }
        const double width = point.x - pendingPoint_->x, height = point.y - pendingPoint_->y;
        if (!std::isfinite(width) || !std::isfinite(height) || std::abs(width) < 1e-9 || std::abs(height) < 1e-9)
            return false;
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        edit.element = Element{BoxPolygon(*pendingPoint_, point)};
        lastPoint_ = point;
        Push(std::move(edit), false);
        return true;
    }

    bool ConfirmCirclePoint(Point point) {
        if (!pendingPoint_) {
            if (DrawingLayerHidden() || !std::isfinite(point.x) || !std::isfinite(point.y)) return false;
            pendingLayer_ = activeLayer_;
            pendingPoint_ = point;
            lastPoint_ = point;
            return true;
        }
        const double radius = std::hypot(point.x - pendingPoint_->x, point.y - pendingPoint_->y);
        if (DrawingLayerHidden() || !std::isfinite(radius) || radius < 1e-9 ||
            !std::isfinite(pendingPoint_->x - radius) || !std::isfinite(pendingPoint_->x + radius) ||
            !std::isfinite(pendingPoint_->y - radius) || !std::isfinite(pendingPoint_->y + radius)) return false;
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        edit.element = Element{Circle{*pendingPoint_, radius}};
        lastPoint_ = point;
        Push(std::move(edit), false);
        return true;
    }

    bool ConfirmQuadrantPoint(Point point) {
        if (DrawingLayerHidden() || !FinitePoint(point)) return false;
        if (!pendingPoint_) {
            pendingLayer_ = activeLayer_;
            pendingPoint_ = point;
            lastPoint_ = point;
            return true;
        }
        const auto arc = QuadrantArc(*pendingPoint_, point);
        if (!arc) return false;
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        edit.element = Element{*arc};
        lastPoint_ = point;
        Push(std::move(edit), false);
        return true;
    }

    bool ConfirmArcPoint(Point point, bool centred) {
        if (DrawingLayerHidden() || !FinitePoint(point)) return false;
        if (!pendingPoint_) {
            pendingLayer_ = activeLayer_;
            pendingPoint_ = point;
            lastPoint_ = point;
            return true;
        }
        if (!pendingArcSecond_) {
            const double distance = std::hypot(point.x - pendingPoint_->x, point.y - pendingPoint_->y);
            if (!std::isfinite(distance) || distance < 1e-9) return false;
            pendingArcSecond_ = point;
            lastPoint_ = point;
            return true;
        }
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        if (centred) {
            CentreArc arc{*pendingPoint_, *pendingArcSecond_, point};
            const auto geometry = Geometry(arc);
            if (!geometry) return false;
            arc.end = ArcPoint(*geometry, geometry->start + geometry->sweep);
            edit.element = Element{arc};
        } else {
            ThreePointArc arc{*pendingPoint_, *pendingArcSecond_, point};
            if (!ValidThreePointArc(arc)) return false;
            edit.element = Element{arc};
        }
        lastPoint_ = point;
        Push(std::move(edit), false);
        return true;
    }

    bool ConfirmPolylinePoint(Point point) {
        if (pendingPolyline_.empty()) {
            if (DrawingLayerHidden()) return false;
            pendingLayer_ = activeLayer_;
        } else if (std::hypot(point.x - pendingPolyline_.back().x, point.y - pendingPolyline_.back().y) < 1e-9) {
            return false;
        }
        pendingPolyline_.push_back(point);
        lastPoint_ = point;
        return true;
    }

    bool FinishPolyline(bool closed = false) {
        if (pendingPolyline_.size() < 2 || DrawingLayerHidden()) return false;
        Edit edit{Edit::Kind::AddElement};
        edit.layer = pendingLayer_;
        if (closed) edit.element = Element{Polygon{std::move(pendingPolyline_)}};
        else edit.element = Element{Polyline{std::move(pendingPolyline_)}};
        Push(std::move(edit), false);
        return true;
    }

    // Undo and Redo return true when the change was to a hidden layer.
    bool Undo() {
        Cancel();
        if (!CanUndo()) return false;
        --cursor_;
        return Revert(history_[cursor_]);
    }

    bool Redo() {
        Cancel();
        if (!CanRedo()) return false;
        const bool hidden = Apply(history_[cursor_]);
        ++cursor_;
        return hidden;
    }

private:
    struct Edit {
        enum class Kind { AddElement, AddLayer, RemoveLayer, RenameLayer, MoveLayer, MovePoints, ReplaceElements };
        Kind kind;
        std::size_t layer = 0;   // layer index (move: source)
        std::size_t target = 0;  // move: destination
        Element element;
        Layer saved;
        wxString oldName;
        wxString newName;
        std::vector<std::size_t> indices;  // MovePoints: document-wide point indices, ascending
        std::vector<Point> before;
        std::vector<Point> after;
        std::vector<std::vector<Element>> beforeLayers;
        std::vector<std::vector<Element>> afterLayers;
        std::vector<std::size_t> affectedLayers;
    };

    template <class Transform>
    CopyResult CopySelection(Point point, Transform transform) {
        Edit edit{Edit::Kind::ReplaceElements};
        edit.beforeLayers.reserve(document_.layers.size());
        edit.afterLayers.resize(document_.layers.size());
        std::size_t index = 0;
        bool hidden = false;
        std::vector<int> used;
        for (const auto& layer : document_.layers)
            for (const auto& element : layer.elements)
                if (const auto* group = As<Group>(element); group && group->symbol) used.push_back(group->symbol->reference);
        int next = 1;
        for (std::size_t layer = 0; layer < document_.layers.size(); ++layer) {
            const auto& elements = document_.layers[layer].elements;
            edit.beforeLayers.push_back(elements);
            edit.afterLayers[layer] = elements;
            for (const auto& element : elements) {
                if (!ElementSelected(element, index)) continue;
                Element copy = element;
                if (auto* group = std::get_if<Group>(&copy.shape); group && group->symbol) {
                    while (std::find(used.begin(), used.end(), next) != used.end()) {
                        if (next == std::numeric_limits<int>::max()) return CopyResult::InvalidGeometry;
                        ++next;
                    }
                    group->symbol->reference = next;
                    used.push_back(next);
                }
                transform(copy);
                if (!ValidElement(copy)) return CopyResult::InvalidGeometry;
                edit.afterLayers[layer].push_back(std::move(copy));
                edit.affectedLayers.push_back(layer);
                hidden = hidden || !document_.layers[layer].visible;
            }
        }
        if (edit.affectedLayers.empty()) return CopyResult::NotReady;
        lastPoint_ = point;
        Push(std::move(edit));
        return hidden ? CopyResult::HiddenLayer : CopyResult::Done;
    }

    bool StretchElement(Element& element, std::size_t& index, Point delta) const {
        bool changed = false;
        ForEachPoint(element, [&](Point& point) {
            if (std::binary_search(selected_.begin(), selected_.end(), index)) {
                point.x += delta.x;
                point.y += delta.y;
                changed = true;
            }
            ++index;
        });
        return changed;
    }

    std::optional<double> ScaleFactor(Point point) const {
        if (!moveFrom_ || !scaleBase_ || !FinitePoint(point)) return {};
        const double base = std::hypot(scaleBase_->x - moveFrom_->x, scaleBase_->y - moveFrom_->y);
        const double distance = std::hypot(point.x - moveFrom_->x, point.y - moveFrom_->y);
        const double factor = distance / base;
        if (!std::isfinite(distance) || !std::isfinite(factor) || factor <= 0) return {};
        return factor;
    }

    static void ScaleElement(Element& element, Point centre, double factor) {
        if (auto* group = std::get_if<Group>(&element.shape)) {
            if (group->symbol) {
                auto& p = group->symbol->hotspot;
                p = {centre.x + (p.x - centre.x) * factor, centre.y + (p.y - centre.y) * factor};
            }
            for (auto& child : group->children) ScaleElement(child, centre, factor);
            return;
        }
        ForEachPoint(element, [&](Point& p) {
            p = {centre.x + (p.x - centre.x) * factor, centre.y + (p.y - centre.y) * factor};
        });
        if (auto* circle = std::get_if<Circle>(&element.shape)) circle->radius *= factor;
        if (auto* text = std::get_if<Text>(&element.shape)) {
            text->size *= factor;
            text->width *= factor;
            text->height *= factor;
            text->descent *= factor;
        }
    }

    static bool MirrorMatrix(Point first, Point second, double& a, double& b) {
        if (!FinitePoint(first) || !FinitePoint(second)) return false;
        const double dx = second.x - first.x, dy = second.y - first.y;
        const double length = std::hypot(dx, dy);
        if (!std::isfinite(length) || length < 1e-9) return false;
        const double x = dx / length, y = dy / length;
        a = x * x - y * y;
        b = 2 * x * y;
        return true;
    }

    static void MirrorElement(Element& element, Point origin, double a, double b) {
        if (auto* group = std::get_if<Group>(&element.shape)) {
            if (group->symbol) {
                auto& p = group->symbol->hotspot;
                const double x = p.x - origin.x, y = p.y - origin.y;
                p = {origin.x + a * x + b * y, origin.y + b * x - a * y};
            }
            for (auto& child : group->children) MirrorElement(child, origin, a, b);
            return;
        }
        if (auto* arc = std::get_if<CentreArc>(&element.shape)) {
            const auto geometry = Geometry(*arc);
            if (geometry) {
                arc->end = ArcPoint(*geometry, geometry->start + geometry->sweep);
                std::swap(arc->start, arc->end);
            }
        }
        ForEachPoint(element, [&](Point& p) {
            const double x = p.x - origin.x, y = p.y - origin.y;
            p = {origin.x + a * x + b * y, origin.y + b * x - a * y};
        });
        if (auto* text = std::get_if<Text>(&element.shape)) {
            text->angle = PositiveAngle(std::atan2(b, a) - text->angle);
            text->mirrored = !text->mirrored;
        }
    }

    static void RotateElement(Element& element, Point centre, double c, double s, double angle) {
        if (auto* group = std::get_if<Group>(&element.shape)) {
            if (group->symbol) {
                auto& p = group->symbol->hotspot;
                const double x = p.x - centre.x, y = p.y - centre.y;
                p = {centre.x + x * c - y * s, centre.y + x * s + y * c};
            }
            for (auto& child : group->children) RotateElement(child, centre, c, s, angle);
            return;
        }
        ForEachPoint(element, [&](Point& p) {
            const double x = p.x - centre.x, y = p.y - centre.y;
            p = {centre.x + x * c - y * s, centre.y + x * s + y * c};
        });
        if (auto* text = std::get_if<Text>(&element.shape)) text->angle = PositiveAngle(text->angle + angle);
    }

    static int GroupDepth(const Element& element) {
        const auto* group = As<Group>(element);
        if (!group) return 0;
        int depth = 0;
        for (const auto& child : group->children) depth = std::max(depth, GroupDepth(child));
        return depth + 1;
    }

    bool ReplaceLayers(const Edit& edit, bool forward) {
        const auto& layers = forward ? edit.afterLayers : edit.beforeLayers;
        bool hidden = false;
        for (const auto index : edit.affectedLayers) {
            if (!document_.layers[index].visible) hidden = true;
        }
        for (std::size_t i = 0; i < layers.size(); ++i)
            document_.layers[i].elements = layers[i];
        return hidden;
    }

    template <class D, class F>
    static void ForEachDocPoint(D& document, F&& visit) {
        std::size_t i = 0;
        for (auto& layer : document.layers) {
            for (auto& element : layer.elements)
                ForEachPoint(element, [&](auto& point) { visit(i++, point); });
        }
    }

    void ResetMove() {
        boxStart_.reset();
        boxEnd_.reset();
        moveFrom_.reset();
        scaleBase_.reset();
        selected_.clear();
        selectionComplete_ = false;
    }

    void AddToSelection(const std::vector<std::size_t>& indices) {
        selected_.insert(selected_.end(), indices.begin(), indices.end());
        std::sort(selected_.begin(), selected_.end());
        selected_.erase(std::unique(selected_.begin(), selected_.end()), selected_.end());
    }

    std::vector<std::size_t> ComputeSelection(Point a, Point b, bool pointsOnly, bool breakOnly) const {
        const bool crossing = b.x < a.x;
        const double minX = std::min(a.x, b.x), maxX = std::max(a.x, b.x);
        const double minY = std::min(a.y, b.y), maxY = std::max(a.y, b.y);
        std::vector<std::size_t> selected;
        std::size_t i = 0;
        for (const auto& layer : document_.layers) {
            for (const auto& element : layer.elements) {
                const std::size_t first = i;
                ForEachPoint(element, [&](const Point& p) {
                    if (pointsOnly && layer.visible && p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY)
                        selected.push_back(i);
                    ++i;
                });
                if (!pointsOnly && (!breakOnly || Breakable(element)) && layer.visible && i != first && ElementInBox(element, minX, minY, maxX, maxY, crossing)) {
                    for (std::size_t index = first; index < i; ++index)
                        selected.push_back(index);
                }
            }
        }
        return selected;
    }

    void SetPoints(const Edit& edit, bool forward) {
        const auto& values = forward ? edit.after : edit.before;
        std::size_t k = 0;
        ForEachDocPoint(document_, [&](std::size_t i, Point& point) {
            if (k < edit.indices.size() && edit.indices[k] == i) point = values[k++];
        });
    }

    bool Drawing() const { return pendingPoint_ || !pendingPolyline_.empty(); }

    static std::size_t Remap(std::size_t index, std::size_t from, std::size_t to) {
        if (index == from) return to;
        if (from < to && index > from && index <= to) return index - 1;
        if (from > to && index >= to && index < from) return index + 1;
        return index;
    }

    void InsertLayer(std::size_t index, const Layer& layer) {
        document_.layers.insert(document_.layers.begin() + index, layer);
        if (activeLayer_ >= index) ++activeLayer_;
    }

    void EraseLayer(std::size_t index) {
        document_.layers.erase(document_.layers.begin() + index);
        if (activeLayer_ > index) --activeLayer_;
        activeLayer_ = std::min(activeLayer_, document_.layers.size() - 1);
    }

    void MoveLayerRaw(std::size_t from, std::size_t to) {
        Layer layer = std::move(document_.layers[from]);
        document_.layers.erase(document_.layers.begin() + from);
        document_.layers.insert(document_.layers.begin() + to, std::move(layer));
        activeLayer_ = Remap(activeLayer_, from, to);
    }

    bool Apply(const Edit& edit) {
        Cancel();
        switch (edit.kind) {
        case Edit::Kind::AddElement:
            document_.layers[edit.layer].elements.push_back(edit.element);
            return !document_.layers[edit.layer].visible;
        case Edit::Kind::AddLayer: InsertLayer(edit.layer, edit.saved); break;
        case Edit::Kind::RemoveLayer: EraseLayer(edit.layer); break;
        case Edit::Kind::RenameLayer: document_.layers[edit.layer].name = edit.newName; break;
        case Edit::Kind::MoveLayer: MoveLayerRaw(edit.layer, edit.target); break;
        case Edit::Kind::MovePoints: SetPoints(edit, true); break;
        case Edit::Kind::ReplaceElements: return ReplaceLayers(edit, true);
        }
        return false;
    }

    bool Revert(const Edit& edit) {
        Cancel();
        switch (edit.kind) {
        case Edit::Kind::AddElement:
            document_.layers[edit.layer].elements.pop_back();
            return !document_.layers[edit.layer].visible;
        case Edit::Kind::AddLayer: EraseLayer(edit.layer); break;
        case Edit::Kind::RemoveLayer: InsertLayer(edit.layer, edit.saved); break;
        case Edit::Kind::RenameLayer: document_.layers[edit.layer].name = edit.oldName; break;
        case Edit::Kind::MoveLayer: MoveLayerRaw(edit.target, edit.layer); break;
        case Edit::Kind::MovePoints: SetPoints(edit, false); break;
        case Edit::Kind::ReplaceElements: return ReplaceLayers(edit, false);
        }
        return false;
    }

    void Push(Edit edit, bool cancel = true) {
        if (cancel) Cancel();
        if (savedCursor_ && *savedCursor_ > cursor_) savedCursor_.reset();
        history_.resize(cursor_);
        Apply(edit);
        history_.push_back(std::move(edit));
        ++cursor_;
    }

    Document document_;
    std::vector<Edit> history_;
    std::size_t cursor_ = 0;
    std::optional<std::size_t> savedCursor_ = 0;
    std::size_t activeLayer_ = 0;
    std::size_t pendingLayer_ = 0;
    std::optional<Point> lastPoint_;
    std::optional<Point> pendingPoint_;
    std::optional<Point> pendingArcSecond_;
    std::vector<Point> pendingPolyline_;
    std::optional<Text> pendingText_;
    std::optional<Point> boxStart_;
    std::optional<Point> boxEnd_;
    std::optional<Point> moveFrom_;
    std::optional<Point> scaleBase_;
    std::vector<std::size_t> selected_;
    bool selectionComplete_ = false;
};

}