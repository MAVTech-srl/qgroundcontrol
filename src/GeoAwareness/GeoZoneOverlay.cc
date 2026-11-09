/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "GeoZoneOverlay.h"
#include <mapbox/earcut.hpp>
#include "clipper.h"

#include <cmath>
#include <QQuickItem>
#include <QMatrix4x4>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGTransformNode>
#include <QSGVertexColorMaterial>
#include <QVariant>
#include <QtConcurrent>
#include <QtQml/QQmlProperty>

#include <algorithm>
#include <array>
#include <vector>

namespace {

double mercatorYFromLatitude(double latitudeDeg)
{
    // Clamp latitude to the valid Web Mercator range to avoid infinities.
    constexpr double kMaxMercatorLat = 85.05112878;
    const double clampedLat = std::clamp(latitudeDeg, -kMaxMercatorLat, kMaxMercatorLat);
    const double latRad = clampedLat * M_PI / 180.0;
    return std::log(std::tan(M_PI / 4.0 + latRad / 2.0));
}

double normalizeDeltaLongitude(double deltaLongitude)
{
    // Project to the nearest wrapped world copy in [-180, 180].
    return std::remainder(deltaLongitude, 360.0);
}

// Decimal places kept when normalizing polygons in Mercator space
constexpr int kClipperPrecision = 8;

// Holes thinner than this (in Mercator radians, roughly one meter) are clipping leftovers along shared zone
// borders, not real gaps. Drawn as holes they show up as hairline cuts in the zone.
constexpr double kMinHoleWidth = 2e-7;

// Zone vertices are (longitude in degrees, Mercator Y in radians)
constexpr double kRadiansPerDegree = M_PI / 180.0;

using Point = std::array<double, 2>;
using Ring = std::vector<Point>;

double signedArea(const Ring& ring)
{
    double sum = 0.0;
    for (size_t i = 0; i < ring.size(); ++i) {
        const Point& a = ring[i];
        const Point& b = ring[(i + 1) % ring.size()];
        sum += a[0] * b[1] - b[0] * a[1];
    }
    return sum / 2.0;
}

// Resolves self-touching and self-crossing rings (earcut needs simple rings and otherwise produces triangles
// outside of the polygon) by a NonZero union, the same fill rule used when clipping the zones.
// Every polygon of the result is returned with its holes.
struct SimplePolygon {
    Ring outer;
    std::vector<Ring> holes;
};

bool isSliver(const Clipper2Lib::PathD& path)
{
    double perimeter = 0.0;
    for (size_t i = 0; i < path.size(); ++i) {
        const Clipper2Lib::PointD& a = path[i];
        const Clipper2Lib::PointD& b = path[(i + 1) % path.size()];
        perimeter += std::hypot((b.x - a.x) * kRadiansPerDegree, b.y - a.y);
    }

    // For a thin shape, width is approximately 2 * area / perimeter
    const double area = std::abs(Clipper2Lib::Area<double>(path)) * kRadiansPerDegree;
    return perimeter == 0.0 || 2.0 * area / perimeter < kMinHoleWidth;
}

void collectPolygons(const Clipper2Lib::PolyPathD& node, std::vector<SimplePolygon>& polygons)
{
    for (const auto& child : node) {
        if (child->IsHole()) {
            continue;
        }

        SimplePolygon polygon;
        for (const Clipper2Lib::PointD& point : child->Polygon()) {
            polygon.outer.push_back({ point.x, point.y });
        }

        for (const auto& hole : *child) {
            // Islands inside the hole are polygons of their own, even if the hole itself is dropped
            collectPolygons(*hole, polygons);
            if (isSliver(hole->Polygon())) {
                continue;
            }

            Ring holeRing;
            for (const Clipper2Lib::PointD& point : hole->Polygon()) {
                holeRing.push_back({ point.x, point.y });
            }
            if (holeRing.size() >= 3) {
                polygon.holes.push_back(std::move(holeRing));
            }
        }

        if (polygon.outer.size() >= 3) {
            polygons.push_back(std::move(polygon));
        }
    }
}

std::vector<SimplePolygon> normalizePolygon(const Ring& outer, const std::vector<Ring>& holes)
{
    const auto toPath = [](const Ring& ring, bool counterClockwise) {
        Clipper2Lib::PathD path;
        path.reserve(ring.size());
        for (const Point& point : ring) {
            path.emplace_back(point[0], point[1]);
        }
        if ((Clipper2Lib::Area<double>(path) > 0) != counterClockwise) {
            std::reverse(path.begin(), path.end());
        }
        return path;
    };

    Clipper2Lib::PathsD paths;
    paths.push_back(toPath(outer, true));
    for (const Ring& hole : holes) {
        paths.push_back(toPath(hole, false));
    }

    Clipper2Lib::ClipperD clipper(kClipperPrecision);
    clipper.AddSubject(paths);
    Clipper2Lib::PolyTreeD tree;
    clipper.Execute(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, tree);

    std::vector<SimplePolygon> polygons;
    collectPolygons(tree, polygons);
    return polygons;
}

// Pixels per degree of longitude / per radian of Mercator Y at a zoom level
double xScaleForZoom(double zoomLevel) { return 256.0 * std::pow(2.0, zoomLevel) / 360.0; }
double yScaleForZoom(double zoomLevel) { return 256.0 * std::pow(2.0, zoomLevel) / (2.0 * M_PI); }

constexpr int kOverlayAlpha = static_cast<int>(0.4f * 255.0f);

// The baked mesh is re-created when the zoom differs by more than this from the bake zoom
constexpr double kMaxZoomDrift = 1.0;

} // namespace

GeoZoneOverlay::GeoZoneOverlay(QQuickItem* parent) : QQuickItem(parent)
{
    setAcceptedMouseButtons(Qt::NoButton);
    setFlag(QQuickItem::ItemHasContents, true);

    connect(this, &QQuickItem::widthChanged, this, &GeoZoneOverlay::refresh);
    connect(this, &QQuickItem::heightChanged, this, &GeoZoneOverlay::refresh);
    connect(this, &QQuickItem::visibleChanged, this, &GeoZoneOverlay::refresh);
}

void GeoZoneOverlay::setMap(QObject* map)
{
    if (_map == map) {
        return;
    }

    if (_map) {
        disconnect(_map, nullptr, this, nullptr);
    }

    _map = map;

    if (_map) {
        // Repaint whenever the map view changes
        connect(_map, SIGNAL(centerChanged(QGeoCoordinate)), this, SLOT(refresh()));
        connect(_map, SIGNAL(zoomLevelChanged(qreal)),       this, SLOT(refresh()));
        connect(_map, SIGNAL(widthChanged()),                this, SLOT(refresh()));
        connect(_map, SIGNAL(heightChanged()),               this, SLOT(refresh()));
    }

    emit mapChanged();
    refresh();
}

void GeoZoneOverlay::setModel(QAbstractItemModel* model)
{
    if (_model == model) {
        return;
    }

    if (_model) {
        disconnect(_model, nullptr, this, nullptr);
    }

    _model = model;
    connectModel(model);
    onModelChanged();
    emit modelChanged();
}

void GeoZoneOverlay::connectModel(QAbstractItemModel* model)
{
    if (!model) {
        return;
    }

    connect(model, &QAbstractItemModel::dataChanged,  this, &GeoZoneOverlay::onModelChanged);
    connect(model, &QAbstractItemModel::rowsInserted, this, &GeoZoneOverlay::onModelChanged);
    connect(model, &QAbstractItemModel::rowsRemoved,  this, &GeoZoneOverlay::onModelChanged);
    connect(model, &QAbstractItemModel::modelReset,   this, &GeoZoneOverlay::onModelChanged);
}

void GeoZoneOverlay::refresh()
{
    // A hidden overlay never gets painted, so there is nothing to keep up to date
    if (isVisible()) {
        update();
    }
}

void GeoZoneOverlay::onModelChanged()
{
    // The cache is rebuilt lazily on the next paint, which also coalesces bursts of model signals
    _cacheDirty = true;
    _geometryDirty = true;
    refresh();
}

void GeoZoneOverlay::rebuildZoneCache()
{
    _cacheDirty = false;
    _zoneCache.clear();

    if (!_model) {
        return;
    }

    const int zoneCount = _model->rowCount();
    QVector<ZoneInput> inputs;
    inputs.reserve(zoneCount);

    for (int row = 0; row < zoneCount; ++row) {
        const QModelIndex index = _model->index(row, 0);
        const QVariantList pathList = index.data(Qt::UserRole + 1).toList(); // PathRole
        if (pathList.size() < 3) {
            continue;
        }

        ZoneInput input;
        input.color = index.data(Qt::UserRole + 2).value<QColor>(); // ColorRole

        input.outerRing.reserve(pathList.size());
        for (const QVariant& coordVar : pathList) {
            const QGeoCoordinate coordinate = coordVar.value<QGeoCoordinate>();
            if (coordinate.isValid()) {
                input.outerRing.append(coordinate);
            }
        }

        if (input.outerRing.size() < 3) {
            continue;
        }

        const QVariantList holeRings = index.data(Qt::UserRole + 5).toList(); // HoleRole
        for (const QVariant& ringVar : holeRings) {
            const QVariantList ring = ringVar.toList();
            if (ring.size() < 3) {
                continue;
            }

            QVector<QGeoCoordinate> holeRing;
            holeRing.reserve(ring.size());
            for (const QVariant& coordVar : ring) {
                const QGeoCoordinate coordinate = coordVar.value<QGeoCoordinate>();
                if (coordinate.isValid()) {
                    holeRing.append(coordinate);
                }
            }

            if (holeRing.size() >= 3) {
                input.holeRings.append(holeRing);
            }
        }

        inputs.append(input);
    }

    // Model access is done, triangulation is pure computation and can run in parallel
    const QList<ZoneRenderData> zones = QtConcurrent::blockingMapped(inputs, [](const ZoneInput& input) {
        return triangulateZone(input);
    });

    _zoneCache.reserve(zones.size());
    for (const ZoneRenderData& zone : zones) {
        if (!zone.indices.isEmpty()) {
            _zoneCache.append(zone);
        }
    }
}

GeoZoneOverlay::ZoneRenderData GeoZoneOverlay::triangulateZone(const ZoneInput& input)
{
    ZoneRenderData zone;
    zone.color = input.color;

    // Unwrap longitudes so rings crossing the antimeridian stay contiguous
    const auto unwrapRing = [](const QVector<QGeoCoordinate>& ring) {
        Ring points;
        points.reserve(static_cast<size_t>(ring.size()));
        double previousRawLon = ring.first().longitude();
        double currentUnwrappedLon = previousRawLon;
        points.push_back({ currentUnwrappedLon, mercatorYFromLatitude(ring.first().latitude()) });
        for (int i = 1; i < ring.size(); ++i) {
            const double rawLon = ring[i].longitude();
            currentUnwrappedLon += normalizeDeltaLongitude(rawLon - previousRawLon);
            points.push_back({ currentUnwrappedLon, mercatorYFromLatitude(ring[i].latitude()) });
            previousRawLon = rawLon;
        }
        return points;
    };

    std::vector<Ring> holeRings;
    holeRings.reserve(static_cast<size_t>(input.holeRings.size()));
    for (const QVector<QGeoCoordinate>& holeRing : input.holeRings) {
        holeRings.push_back(unwrapRing(holeRing));
    }

    const std::vector<SimplePolygon> polygons = normalizePolygon(unwrapRing(input.outerRing), holeRings);
    if (polygons.empty()) {
        return zone;
    }

    std::vector<Point> vertices;
    std::vector<uint32_t> indices;
    double polygonArea = 0.0;
    for (const SimplePolygon& polygon : polygons) {
        std::vector<Ring> rings;
        rings.push_back(polygon.outer);
        rings.insert(rings.end(), polygon.holes.begin(), polygon.holes.end());

        std::vector<uint32_t> polygonIndices = mapbox::earcut<uint32_t>(rings);
        const uint32_t base = static_cast<uint32_t>(vertices.size());

        if (polygonIndices.empty()) {
            // Last resort, render the outer shell only
            const uint32_t outerCount = static_cast<uint32_t>(polygon.outer.size());
            for (uint32_t i = 1; i + 1 < outerCount; ++i) {
                polygonIndices.insert(polygonIndices.end(), { 0, i, i + 1 });
            }
            vertices.insert(vertices.end(), polygon.outer.begin(), polygon.outer.end());
        } else {
            for (const Ring& ring : rings) {
                vertices.insert(vertices.end(), ring.begin(), ring.end());
            }
        }

        for (const uint32_t index : polygonIndices) {
            indices.push_back(base + index);
        }

        polygonArea += std::abs(signedArea(polygon.outer));
        for (const Ring& hole : polygon.holes) {
            polygonArea -= std::abs(signedArea(hole));
        }
    }

    if (indices.empty()) {
        return zone;
    }

    // Diagnostic: the triangles must cover exactly the polygon (outer rings minus holes)
    {
        double triangleArea = 0.0;
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            const Point& a = vertices[indices[i]];
            const Point& b = vertices[indices[i + 1]];
            const Point& c = vertices[indices[i + 2]];
            triangleArea += std::abs((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) / 2.0;
        }

        const double relativeError = std::abs(triangleArea - polygonArea) / std::max(polygonArea, 1e-30);
        if (relativeError > 1e-2) {
            const QGeoCoordinate& first = input.outerRing.first();
            qWarning() << "GeoZoneOverlay: bad triangulation, relative area error" << relativeError
                       << "polygonArea" << polygonArea << "triangleArea" << triangleArea
                       << "outer" << input.outerRing.size() << "holes" << input.holeRings.size()
                       << "color" << input.color.name() << "firstVertex(lat,lon)" << first.latitude() << first.longitude();
        }
    }

    zone.minLon = zone.minMercY = std::numeric_limits<double>::max();
    zone.maxLon = zone.maxMercY = std::numeric_limits<double>::lowest();
    zone.vertices.reserve(static_cast<int>(vertices.size()));
    for (const Point& point : vertices) {
        zone.vertices.append(QPointF(point[0], point[1]));
        zone.minLon = std::min(zone.minLon, point[0]);
        zone.maxLon = std::max(zone.maxLon, point[0]);
        zone.minMercY = std::min(zone.minMercY, point[1]);
        zone.maxMercY = std::max(zone.maxMercY, point[1]);
    }

    zone.indices.reserve(static_cast<int>(indices.size()));
    for (const uint32_t index : indices) {
        zone.indices.append(index);
    }

    return zone;
}

bool GeoZoneOverlay::bakedViewContains(double zoomLevel, double offsetX, double offsetY, double mapWidth, double mapHeight) const
{
    if (std::abs(zoomLevel - _bakeZoom) > kMaxZoomDrift) {
        return false;
    }

    // Visible area expressed in bake pixel space
    const double scale = std::pow(2.0, zoomLevel - _bakeZoom);
    const QRectF view(-mapWidth / 2.0 / scale - offsetX, -mapHeight / 2.0 / scale - offsetY,
                      mapWidth / scale, mapHeight / scale);
    return _bakeRect.contains(view);
}

void GeoZoneOverlay::bakeGeometry(QSGGeometryNode* node, const QGeoCoordinate& center, double zoomLevel, double mapWidth, double mapHeight)
{
    _bakeZoom = zoomLevel;
    _bakeLon = center.longitude();
    _bakeMercY = mercatorYFromLatitude(center.latitude());

    const double xScale = xScaleForZoom(_bakeZoom);
    const double yScale = yScaleForZoom(_bakeZoom);

    // Bake the visible area plus one screen of margin on every side so that panning does not trigger a re-bake right away
    const double margin = std::max(mapWidth, mapHeight);
    _bakeRect = QRectF(-mapWidth / 2.0 - margin, -mapHeight / 2.0 - margin, mapWidth + 2.0 * margin, mapHeight + 2.0 * margin);

    const double minLon = _bakeLon + _bakeRect.left() / xScale;
    const double maxLon = _bakeLon + _bakeRect.right() / xScale;
    const double maxMercY = _bakeMercY - _bakeRect.top() / yScale;
    const double minMercY = _bakeMercY - _bakeRect.bottom() / yScale;

    QVector<const ZoneRenderData*> zones;
    int vertexCount = 0;
    int indexCount = 0;
    for (const ZoneRenderData& zone : std::as_const(_zoneCache)) {
        if (zone.maxLon < minLon || zone.minLon > maxLon || zone.maxMercY < minMercY || zone.minMercY > maxMercY) {
            continue;
        }

        zones.append(&zone);
        vertexCount += zone.vertices.size();
        indexCount += zone.indices.size();
    }

    const int indexType = vertexCount <= std::numeric_limits<quint16>::max() ? QSGGeometry::UnsignedShortType : QSGGeometry::UnsignedIntType;
    QSGGeometry* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), vertexCount, indexCount, indexType);
    geometry->setDrawingMode(QSGGeometry::DrawTriangles);

    QSGGeometry::ColoredPoint2D* vertices = geometry->vertexDataAsColoredPoint2D();
    quint16* shortIndices = indexType == QSGGeometry::UnsignedShortType ? geometry->indexDataAsUShort() : nullptr;
    quint32* intIndices = indexType == QSGGeometry::UnsignedIntType ? geometry->indexDataAsUInt() : nullptr;

    int vertexOffset = 0;
    int indexOffset = 0;
    for (const ZoneRenderData* zone : std::as_const(zones)) {
        // Premultiplied alpha
        const int r = zone->color.red()   * kOverlayAlpha / 255;
        const int g = zone->color.green() * kOverlayAlpha / 255;
        const int b = zone->color.blue()  * kOverlayAlpha / 255;

        for (const QPointF& point : zone->vertices) {
            vertices[vertexOffset++].set((point.x() - _bakeLon) * xScale, (_bakeMercY - point.y()) * yScale, r, g, b, kOverlayAlpha);
        }

        const quint32 base = static_cast<quint32>(vertexOffset - zone->vertices.size());
        for (const quint32 index : zone->indices) {
            if (shortIndices) {
                shortIndices[indexOffset++] = static_cast<quint16>(base + index);
            } else {
                intIndices[indexOffset++] = base + index;
            }
        }
    }

    // The node owns its geometry and frees the previous one itself
    node->setGeometry(geometry);
    node->markDirty(QSGNode::DirtyGeometry);
    _geometryDirty = false;
}

QSGNode* GeoZoneOverlay::updatePaintNode(QSGNode* oldNode, QQuickItem::UpdatePaintNodeData*)
{
    if (!_map || !_model) {
        delete oldNode;
        _geometryDirty = true;
        return nullptr;
    }

    const QGeoCoordinate center = QQmlProperty::read(_map, "center").value<QGeoCoordinate>();
    const double zoomLevel = QQmlProperty::read(_map, "zoomLevel").toDouble();
    const double mapWidth  = QQmlProperty::read(_map, "width").toDouble();
    const double mapHeight = QQmlProperty::read(_map, "height").toDouble();

    QSGTransformNode* transformNode = static_cast<QSGTransformNode*>(oldNode);
    QSGGeometryNode* fillNode = nullptr;
    if (transformNode) {
        fillNode = static_cast<QSGGeometryNode*>(transformNode->firstChild());
    } else {
        transformNode = new QSGTransformNode;

        fillNode = new QSGGeometryNode;
        QSGVertexColorMaterial* material = new QSGVertexColorMaterial;
        material->setFlag(QSGMaterial::Blending, true);
        // Keeps the renderer from baking the pan/zoom matrix into the vertices on the CPU
        material->setFlag(QSGMaterial::RequiresFullMatrix, true);

        fillNode->setFlag(QSGNode::OwnsGeometry);
        fillNode->setFlag(QSGNode::OwnsMaterial);
        fillNode->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0));
        fillNode->setMaterial(material);
        transformNode->appendChildNode(fillNode);
        _geometryDirty = true;
    }

    if (!center.isValid() || mapWidth <= 0.0 || mapHeight <= 0.0) {
        return transformNode;
    }

    if (_cacheDirty) {
        rebuildZoneCache();
        _geometryDirty = true;
    }

    const double centerMercY = mercatorYFromLatitude(center.latitude());

    // Offset of the current center relative to the bake center, in bake pixel space
    double offsetX = (_bakeLon - center.longitude()) * xScaleForZoom(_bakeZoom);
    double offsetY = (centerMercY - _bakeMercY) * yScaleForZoom(_bakeZoom);

    if (_geometryDirty || !bakedViewContains(zoomLevel, offsetX, offsetY, mapWidth, mapHeight)) {
        bakeGeometry(fillNode, center, zoomLevel, mapWidth, mapHeight);
        offsetX = 0.0;
        offsetY = 0.0;
    }

    // screen = mapSize / 2 + scale * (bakedVertex + offset)
    const double scale = std::pow(2.0, zoomLevel - _bakeZoom);
    QMatrix4x4 matrix;
    matrix.translate(static_cast<float>(mapWidth / 2.0), static_cast<float>(mapHeight / 2.0));
    matrix.scale(static_cast<float>(scale), static_cast<float>(scale));
    matrix.translate(static_cast<float>(offsetX), static_cast<float>(offsetY));
    transformNode->setMatrix(matrix);

    return transformNode;
}
