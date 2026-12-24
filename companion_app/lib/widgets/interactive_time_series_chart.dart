import 'dart:math' as math;
import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:intl/intl.dart';
import '../theme/app_theme.dart';

/// Immutable horizontal viewport window `[viewMinX, viewMaxX]` clamped within
/// `[dataMinX, dataMaxX]`.
class TimeChartViewport {
  final double dataMinX;
  final double dataMaxX;
  final double viewMinX;
  final double viewMaxX;
  final double minSpanMs;

  const TimeChartViewport._({
    required this.dataMinX,
    required this.dataMaxX,
    required this.viewMinX,
    required this.viewMaxX,
    required this.minSpanMs,
  });

  factory TimeChartViewport.full({
    required double dataMinX,
    required double dataMaxX,
    double minSpanMs = 10000.0,
  }) {
    final safeMax = dataMaxX > dataMinX ? dataMaxX : dataMinX + 1.0;
    final dataSpan = safeMax - dataMinX;
    final effMinSpan = _effectiveMinSpan(dataSpan, minSpanMs);
    return TimeChartViewport._(
      dataMinX: dataMinX,
      dataMaxX: safeMax,
      viewMinX: dataMinX,
      viewMaxX: safeMax,
      minSpanMs: effMinSpan,
    );
  }

  static double _effectiveMinSpan(double dataSpan, double requestedMinSpanMs) {
    if (dataSpan <= 1000.0) return dataSpan;
    return math.min(
      dataSpan,
      math.max(1000.0, math.min(requestedMinSpanMs, dataSpan / 2.0)),
    );
  }

  double get dataSpan => dataMaxX - dataMinX;
  double get viewSpan => viewMaxX - viewMinX;
  bool get canZoom => dataSpan > minSpanMs * 1.01;
  bool get isZoomed => viewSpan < dataSpan * 0.995;
  double get zoomFactor => viewSpan > 0 ? dataSpan / viewSpan : 1.0;

  double get startFraction =>
      dataSpan > 0 ? ((viewMinX - dataMinX) / dataSpan).clamp(0.0, 1.0) : 0.0;

  double get widthFraction =>
      dataSpan > 0 ? (viewSpan / dataSpan).clamp(0.0, 1.0) : 1.0;

  TimeChartViewport reset() {
    return TimeChartViewport._(
      dataMinX: dataMinX,
      dataMaxX: dataMaxX,
      viewMinX: dataMinX,
      viewMaxX: dataMaxX,
      minSpanMs: minSpanMs,
    );
  }

  /// Zooms and pans simultaneously from this anchor viewport so the timestamp
  /// under [startFocalFraction] stays under [currentFocalFraction] at [scale].
  TimeChartViewport transformFromAnchor({
    required double scale,
    required double startFocalFraction,
    required double currentFocalFraction,
  }) {
    if (!canZoom || !scale.isFinite || scale <= 0) return this;
    final clampedStart = startFocalFraction.clamp(0.0, 1.0);
    final anchorX = viewMinX + clampedStart * viewSpan;
    final targetSpan = (viewSpan / scale).clamp(minSpanMs, dataSpan);
    if (targetSpan >= dataSpan * 0.995) {
      return reset();
    }

    var newMin = anchorX - currentFocalFraction * targetSpan;
    var newMax = newMin + targetSpan;
    if (newMin < dataMinX) {
      newMin = dataMinX;
      newMax = dataMinX + targetSpan;
    } else if (newMax > dataMaxX) {
      newMax = dataMaxX;
      newMin = dataMaxX - targetSpan;
    }

    return TimeChartViewport._(
      dataMinX: dataMinX,
      dataMaxX: dataMaxX,
      viewMinX: newMin.clamp(dataMinX, dataMaxX),
      viewMaxX: newMax.clamp(dataMinX, dataMaxX),
      minSpanMs: minSpanMs,
    );
  }

  /// Zooms around [focalFraction] in `[0, 1]` by [factor] (`>1` zooms in).
  TimeChartViewport zoomByFactor(
    double factor, {
    required double focalFraction,
  }) {
    final f = focalFraction.clamp(0.0, 1.0);
    return transformFromAnchor(
      scale: factor,
      startFocalFraction: f,
      currentFocalFraction: f,
    );
  }

  /// Pans horizontally by [deltaFraction] of the visible width. Positive
  /// values drag content right (showing earlier timestamps).
  TimeChartViewport panByFraction(double deltaFraction) {
    if (!isZoomed || !deltaFraction.isFinite || deltaFraction == 0.0) {
      return this;
    }
    final span = viewSpan;
    final deltaX = -deltaFraction * span;
    var newMin = viewMinX + deltaX;
    var newMax = newMin + span;
    if (newMin < dataMinX) {
      newMin = dataMinX;
      newMax = dataMinX + span;
    } else if (newMax > dataMaxX) {
      newMax = dataMaxX;
      newMin = dataMaxX - span;
    }
    return TimeChartViewport._(
      dataMinX: dataMinX,
      dataMaxX: dataMaxX,
      viewMinX: newMin.clamp(dataMinX, dataMaxX),
      viewMaxX: newMax.clamp(dataMinX, dataMaxX),
      minSpanMs: minSpanMs,
    );
  }

  /// Updates the underlying data range while keeping an active zoomed window
  /// stable (clamped into the new bounds) as live samples arrive.
  TimeChartViewport reconcileDataBounds({
    required double newDataMinX,
    required double newDataMaxX,
    required double requestedMinSpanMs,
  }) {
    final safeMax = newDataMaxX > newDataMinX ? newDataMaxX : newDataMinX + 1.0;
    final newDataSpan = safeMax - newDataMinX;
    final newEffMinSpan = _effectiveMinSpan(newDataSpan, requestedMinSpanMs);

    if (!isZoomed) {
      return TimeChartViewport._(
        dataMinX: newDataMinX,
        dataMaxX: safeMax,
        viewMinX: newDataMinX,
        viewMaxX: safeMax,
        minSpanMs: newEffMinSpan,
      );
    }

    // If the previously viewed range no longer overlaps the new dataset, reset.
    if (viewMaxX <= newDataMinX || viewMinX >= safeMax) {
      return TimeChartViewport.full(
        dataMinX: newDataMinX,
        dataMaxX: safeMax,
        minSpanMs: requestedMinSpanMs,
      );
    }

    final preservedSpan = viewSpan.clamp(newEffMinSpan, newDataSpan);
    if (preservedSpan >= newDataSpan * 0.995) {
      return TimeChartViewport.full(
        dataMinX: newDataMinX,
        dataMaxX: safeMax,
        minSpanMs: requestedMinSpanMs,
      );
    }

    final maxStart = safeMax - preservedSpan;
    final newMin = viewMinX.clamp(newDataMinX, maxStart);
    return TimeChartViewport._(
      dataMinX: newDataMinX,
      dataMaxX: safeMax,
      viewMinX: newMin,
      viewMaxX: newMin + preservedSpan,
      minSpanMs: newEffMinSpan,
    );
  }
}

/// Finds the index of the nearest non-null spot in [spots] inside
/// `[viewMinX, viewMaxX]` to [targetX]. Returns `null` if no valid spot is
/// currently visible.
int? findNearestVisibleSpotIndex(
  List<FlSpot> spots, {
  required double targetX,
  required double viewMinX,
  required double viewMaxX,
}) {
  const eps = 1e-3;
  int? bestIdx;
  double bestDist = double.infinity;

  for (int i = 0; i < spots.length; i++) {
    final s = spots[i];
    if (s.isNull()) continue;
    if (s.x < viewMinX - eps || s.x > viewMaxX + eps) continue;
    final dist = (s.x - targetX).abs();
    if (dist < bestDist) {
      bestDist = dist;
      bestIdx = i;
    }
  }
  return bestIdx;
}

/// Computes the exact Y bounds across [spots] within `[viewMinX, viewMaxX]`,
/// including linearly interpolated crossings at the left and right viewport
/// edges (`minY`/`maxY`) so the curve never overflows vertically when clipped
/// horizontally, plus actual in-view sample bounds (`sampleMinY`/`sampleMaxY`).
({
  double minY,
  double maxY,
  double? sampleMinY,
  double? sampleMaxY,
  int visibleCount,
})? computeVisibleYBounds(
  List<FlSpot> spots, {
  required double viewMinX,
  required double viewMaxX,
}) {
  const eps = 1e-3;
  double minY = double.infinity;
  double maxY = double.negativeInfinity;
  double sampleMinY = double.infinity;
  double sampleMaxY = double.negativeInfinity;
  int visibleCount = 0;

  void includeY(double y) {
    if (!y.isFinite) return;
    if (y < minY) minY = y;
    if (y > maxY) maxY = y;
  }

  for (int i = 0; i < spots.length; i++) {
    final curr = spots[i];
    if (curr.isNull()) continue;

    if (curr.x >= viewMinX - eps && curr.x <= viewMaxX + eps) {
      visibleCount++;
      includeY(curr.y);
      if (curr.y.isFinite) {
        if (curr.y < sampleMinY) sampleMinY = curr.y;
        if (curr.y > sampleMaxY) sampleMaxY = curr.y;
      }
    }

    if (i > 0) {
      final prev = spots[i - 1];
      if (prev.isNotNull() && curr.x > prev.x) {
        final dx = curr.x - prev.x;
        if (prev.x < viewMinX && curr.x > viewMinX) {
          final t = (viewMinX - prev.x) / dx;
          includeY(prev.y + (curr.y - prev.y) * t);
        }
        if (prev.x < viewMaxX && curr.x > viewMaxX) {
          final t = (viewMaxX - prev.x) / dx;
          includeY(prev.y + (curr.y - prev.y) * t);
        }
      }
    }
  }

  if (minY == double.infinity || maxY == double.negativeInfinity) {
    return null;
  }
  return (
    minY: minY,
    maxY: maxY,
    sampleMinY: sampleMinY == double.infinity ? null : sampleMinY,
    sampleMaxY: sampleMaxY == double.negativeInfinity ? null : sampleMaxY,
    visibleCount: visibleCount,
  );
}

/// Formats a tooltip timestamp with both calendar date and clock time.
String formatChartTooltipDateTime(DateTime dt, {bool includeSeconds = true}) {
  return includeSeconds
      ? DateFormat('dd MMM HH:mm:ss').format(dt)
      : DateFormat('dd MMM HH:mm').format(dt);
}

/// Formats an X-axis tick label appropriate for [xIntervalMs].
String formatChartXAxisTick(DateTime dt, {required double xIntervalMs}) {
  if (xIntervalMs >= 86400000.0) {
    return DateFormat('dd MMM').format(dt);
  }
  if (xIntervalMs < 60000.0) {
    return DateFormat('HH:mm:ss').format(dt);
  }
  return DateFormat('HH:mm').format(dt);
}

/// Formats a compact zoomed window span label (omitting repeated date when both
/// endpoints fall on the same local calendar day).
String formatZoomedWindowLabel(double viewMinX, double viewMaxX) {
  final start = DateTime.fromMillisecondsSinceEpoch(viewMinX.round());
  final end = DateTime.fromMillisecondsSinceEpoch(viewMaxX.round());
  final sameDay = start.year == end.year &&
      start.month == end.month &&
      start.day == end.day;
  final showSeconds = (viewMaxX - viewMinX) < 5 * 60 * 1000.0;
  final timeFmt = showSeconds ? DateFormat('HH:mm:ss') : DateFormat('HH:mm');
  final dateTimeFmt =
      showSeconds ? DateFormat('dd MMM HH:mm:ss') : DateFormat('dd MMM HH:mm');

  if (sameDay) {
    return '${dateTimeFmt.format(start)} – ${timeFmt.format(end)}';
  }
  return '${dateTimeFmt.format(start)} – ${dateTimeFmt.format(end)}';
}

/// Formats a compact zoom multiplier label (e.g. `2.5x`, `14x`).
String formatZoomFactorLabel(double zoomFactor) {
  if (zoomFactor >= 10.0) {
    return '${zoomFactor.round()}x';
  }
  return '${zoomFactor.toStringAsFixed(1)}x';
}

/// Reusable interactive wrapper for `fl_chart` time-series `LineChart`s.
///
/// Gesture model (coexists cleanly with a parent vertical `ListView`):
/// - **Pinch (2 fingers):** horizontal zoom + pan anchored under the fingers.
/// - **Double-tap:** zoom in 2.5x centered on tap (or reset to 1x when zoomed).
/// - **1-finger horizontal drag (when zoomed):** pan left/right through time.
/// - **Long-press + drag:** inspect values with floating date/time popup.
class InteractiveTimeSeriesViewport extends StatefulWidget {
  final double dataMinX;
  final double dataMaxX;
  final List<FlSpot> scrubSpots;
  final double leftReservedSize;
  final double rightReservedSize;
  final double chartHeight;
  final double minZoomSpanMs;
  final bool zoomEnabled;
  final Object? resetKey;
  final Color accentColor;
  final LineChartData Function(
    BuildContext context,
    TimeChartViewport viewport,
    int? activeSpotIndex,
  ) chartDataBuilder;
  final Widget Function(
    BuildContext context,
    TimeChartViewport viewport,
    int? activeSpotIndex,
    VoidCallback resetZoom,
    Widget interactiveChart,
  ) layoutBuilder;

  const InteractiveTimeSeriesViewport({
    super.key,
    required this.dataMinX,
    required this.dataMaxX,
    required this.scrubSpots,
    required this.leftReservedSize,
    this.rightReservedSize = 0.0,
    required this.chartHeight,
    this.minZoomSpanMs = 10000.0,
    this.zoomEnabled = true,
    this.resetKey,
    this.accentColor = WatchTheme.plotBlue,
    required this.chartDataBuilder,
    required this.layoutBuilder,
  });

  @override
  State<InteractiveTimeSeriesViewport> createState() =>
      _InteractiveTimeSeriesViewportState();
}

class _InteractiveTimeSeriesViewportState
    extends State<InteractiveTimeSeriesViewport> {
  static const double _kDoubleTapZoomFactor = 2.5;
  static const double _kMinPinchSpanPx = 20.0;
  static const Duration _kLongPressDuration = Duration(milliseconds: 280);

  late TimeChartViewport _viewport;
  int? _activeSpotIndex;

  // Pinch gesture anchor state
  TimeChartViewport? _pinchAnchorViewport;
  double _pinchStartFocalFraction = 0.5;
  double _pinchStartSpanPx = _kMinPinchSpanPx;

  // Double-tap anchor X
  double _lastDoubleTapLocalX = 0.0;

  // Measured widget width from LayoutBuilder
  double _lastChartWidth = 1.0;

  @override
  void initState() {
    super.initState();
    _viewport = TimeChartViewport.full(
      dataMinX: widget.dataMinX,
      dataMaxX: widget.dataMaxX,
      minSpanMs: widget.minZoomSpanMs,
    );
  }

  @override
  void didUpdateWidget(covariant InteractiveTimeSeriesViewport oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (widget.resetKey != oldWidget.resetKey) {
      _viewport = TimeChartViewport.full(
        dataMinX: widget.dataMinX,
        dataMaxX: widget.dataMaxX,
        minSpanMs: widget.minZoomSpanMs,
      );
      _activeSpotIndex = null;
      _pinchAnchorViewport = null;
      return;
    }

    if (!widget.zoomEnabled && _viewport.isZoomed) {
      _viewport = TimeChartViewport.full(
        dataMinX: widget.dataMinX,
        dataMaxX: widget.dataMaxX,
        minSpanMs: widget.minZoomSpanMs,
      );
      _pinchAnchorViewport = null;
    } else if (widget.dataMinX != oldWidget.dataMinX ||
        widget.dataMaxX != oldWidget.dataMaxX ||
        widget.minZoomSpanMs != oldWidget.minZoomSpanMs) {
      _viewport = _viewport.reconcileDataBounds(
        newDataMinX: widget.dataMinX,
        newDataMaxX: widget.dataMaxX,
        requestedMinSpanMs: widget.minZoomSpanMs,
      );
      if (_pinchAnchorViewport != null) {
        _pinchAnchorViewport = _pinchAnchorViewport!.reconcileDataBounds(
          newDataMinX: widget.dataMinX,
          newDataMaxX: widget.dataMaxX,
          requestedMinSpanMs: widget.minZoomSpanMs,
        );
      }
    }

    if (_activeSpotIndex != null) {
      final idx = _activeSpotIndex!;
      if (idx < 0 ||
          idx >= widget.scrubSpots.length ||
          widget.scrubSpots[idx].isNull()) {
        _activeSpotIndex = null;
      }
    }
  }

  double get _plotWidth => math.max(
        1.0,
        _lastChartWidth - widget.leftReservedSize - widget.rightReservedSize,
      );

  double _localXToFraction(double localX, {bool clamp = true}) {
    final raw = (localX - widget.leftReservedSize) / _plotWidth;
    return clamp ? raw.clamp(0.0, 1.0) : raw;
  }

  void _resetZoom() {
    if (!_viewport.isZoomed && _activeSpotIndex == null) return;
    setState(() {
      _viewport = _viewport.reset();
      _activeSpotIndex = null;
      _pinchAnchorViewport = null;
    });
  }

  void _handlePinchStart(double focalX, double spanPx) {
    if (!widget.zoomEnabled || !_viewport.canZoom) return;
    _pinchAnchorViewport = _viewport;
    _pinchStartFocalFraction = _localXToFraction(focalX);
    _pinchStartSpanPx = math.max(_kMinPinchSpanPx, spanPx);
    if (_activeSpotIndex != null) {
      setState(() => _activeSpotIndex = null);
    }
  }

  void _handlePinchUpdate(double focalX, double spanPx) {
    final anchor = _pinchAnchorViewport;
    if (anchor == null || !widget.zoomEnabled || !anchor.canZoom) return;
    final scale = math.max(_kMinPinchSpanPx, spanPx) / _pinchStartSpanPx;
    final currFocalFrac = _localXToFraction(focalX, clamp: false);
    final next = anchor.transformFromAnchor(
      scale: scale,
      startFocalFraction: _pinchStartFocalFraction,
      currentFocalFraction: currFocalFrac,
    );
    if (next.viewMinX != _viewport.viewMinX ||
        next.viewMaxX != _viewport.viewMaxX) {
      setState(() {
        _viewport = next;
        _activeSpotIndex = null;
      });
    }
  }

  void _handlePinchEnd() {
    _pinchAnchorViewport = null;
  }

  void _handleHorizontalPanUpdate(DragUpdateDetails details) {
    if (!widget.zoomEnabled || !_viewport.isZoomed) return;
    final next = _viewport.panByFraction(details.delta.dx / _plotWidth);
    if (next.viewMinX != _viewport.viewMinX ||
        next.viewMaxX != _viewport.viewMaxX) {
      setState(() {
        _viewport = next;
        _activeSpotIndex = null;
      });
    }
  }

  void _handleDoubleTap() {
    if (!widget.zoomEnabled || !_viewport.canZoom) return;
    setState(() {
      _activeSpotIndex = null;
      if (_viewport.isZoomed) {
        _viewport = _viewport.reset();
      } else {
        final focal = _localXToFraction(_lastDoubleTapLocalX);
        _viewport = _viewport.zoomByFactor(
          _kDoubleTapZoomFactor,
          focalFraction: focal,
        );
      }
    });
  }

  void _updateScrubAt(double localX, {bool haptic = false}) {
    final frac = _localXToFraction(localX);
    final targetX = _viewport.viewMinX + frac * _viewport.viewSpan;
    final nearest = findNearestVisibleSpotIndex(
      widget.scrubSpots,
      targetX: targetX,
      viewMinX: _viewport.viewMinX,
      viewMaxX: _viewport.viewMaxX,
    );
    if (haptic && nearest != null) {
      HapticFeedback.selectionClick();
    }
    if (nearest != _activeSpotIndex) {
      setState(() => _activeSpotIndex = nearest);
    }
  }

  void _clearScrub() {
    if (_activeSpotIndex != null) {
      setState(() => _activeSpotIndex = null);
    }
  }

  Widget _buildZoomBar() {
    final rangeLabel = formatZoomedWindowLabel(
      _viewport.viewMinX,
      _viewport.viewMaxX,
    );
    final zoomLabel = formatZoomFactorLabel(_viewport.zoomFactor);

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Expanded(
              child: Text(
                rangeLabel,
                maxLines: 1,
                overflow: TextOverflow.ellipsis,
                style: WatchTheme.monoMicro(
                  fontSize: 12,
                  color: WatchTheme.textMuted,
                ),
              ),
            ),
            const SizedBox(width: 8),
            InkWell(
              borderRadius: BorderRadius.circular(6),
              onTap: _resetZoom,
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
                child: Text(
                  '$zoomLabel · Reset',
                  style: WatchTheme.monoMicro(
                    fontSize: 12,
                    fontWeight: FontWeight.w600,
                    color: widget.accentColor,
                  ),
                ),
              ),
            ),
          ],
        ),
        const SizedBox(height: 5),
        Padding(
          padding: EdgeInsets.only(
            left: widget.leftReservedSize,
            right: widget.rightReservedSize,
          ),
          child: _ViewportScrollTrack(
            startFraction: _viewport.startFraction,
            widthFraction: _viewport.widthFraction,
            color: widget.accentColor,
          ),
        ),
        const SizedBox(height: 6),
      ],
    );
  }

  @override
  Widget build(BuildContext context) {
    final validActiveIdx = (_activeSpotIndex != null &&
            _activeSpotIndex! >= 0 &&
            _activeSpotIndex! < widget.scrubSpots.length &&
            widget.scrubSpots[_activeSpotIndex!].isNotNull())
        ? _activeSpotIndex
        : null;

    final interactiveChart = Column(
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (_viewport.isZoomed) _buildZoomBar(),
        SizedBox(
          height: widget.chartHeight,
          child: LayoutBuilder(
            builder: (context, constraints) {
              _lastChartWidth = math.max(1.0, constraints.maxWidth);
              final chartData = widget.chartDataBuilder(
                context,
                _viewport,
                validActiveIdx,
              );

              return RawGestureDetector(
                behavior: HitTestBehavior.opaque,
                gestures: <Type, GestureRecognizerFactory>{
                  _ChartPinchGestureRecognizer:
                      GestureRecognizerFactoryWithHandlers<
                          _ChartPinchGestureRecognizer>(
                    () => _ChartPinchGestureRecognizer(debugOwner: this),
                    (_ChartPinchGestureRecognizer instance) {
                      instance
                        ..zoomEnabled = widget.zoomEnabled && _viewport.canZoom
                        ..onPinchStart = _handlePinchStart
                        ..onPinchUpdate = _handlePinchUpdate
                        ..onPinchEnd = _handlePinchEnd;
                    },
                  ),
                  _ConditionalHorizontalDragGestureRecognizer:
                      GestureRecognizerFactoryWithHandlers<
                          _ConditionalHorizontalDragGestureRecognizer>(
                    () => _ConditionalHorizontalDragGestureRecognizer(
                      debugOwner: this,
                    ),
                    (_ConditionalHorizontalDragGestureRecognizer instance) {
                      instance
                        ..panEnabled = widget.zoomEnabled && _viewport.isZoomed
                        ..onUpdate = _handleHorizontalPanUpdate;
                    },
                  ),
                  LongPressGestureRecognizer:
                      GestureRecognizerFactoryWithHandlers<
                          LongPressGestureRecognizer>(
                    () => LongPressGestureRecognizer(
                      duration: _kLongPressDuration,
                      debugOwner: this,
                    ),
                    (LongPressGestureRecognizer instance) {
                      instance.onLongPressStart = (details) {
                        _updateScrubAt(details.localPosition.dx, haptic: true);
                      };
                      instance.onLongPressMoveUpdate = (details) {
                        _updateScrubAt(details.localPosition.dx);
                      };
                      instance.onLongPressEnd = (_) {
                        _clearScrub();
                      };
                      instance.onLongPressCancel = _clearScrub;
                    },
                  ),
                  DoubleTapGestureRecognizer:
                      GestureRecognizerFactoryWithHandlers<
                          DoubleTapGestureRecognizer>(
                    () => DoubleTapGestureRecognizer(debugOwner: this),
                    (DoubleTapGestureRecognizer instance) {
                      instance.onDoubleTapDown = (details) {
                        _lastDoubleTapLocalX = details.localPosition.dx;
                      };
                      instance.onDoubleTap = _handleDoubleTap;
                    },
                  ),
                },
                child: IgnorePointer(
                  child: LineChart(
                    duration: Duration.zero,
                    chartData,
                  ),
                ),
              );
            },
          ),
        ),
      ],
    );

    return widget.layoutBuilder(
      context,
      _viewport,
      validActiveIdx,
      _resetZoom,
      interactiveChart,
    );
  }
}

/// Hairline horizontal track showing where the zoomed window sits inside the
/// full dataset timeline.
class _ViewportScrollTrack extends StatelessWidget {
  final double startFraction;
  final double widthFraction;
  final Color color;

  const _ViewportScrollTrack({
    required this.startFraction,
    required this.widthFraction,
    required this.color,
  });

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: 3,
      child: LayoutBuilder(
        builder: (context, constraints) {
          final totalW = constraints.maxWidth;
          final thumbW = math.max(12.0, totalW * widthFraction);
          final maxLeft = math.max(0.0, totalW - thumbW);
          final left = (totalW * startFraction).clamp(0.0, maxLeft);

          return Stack(
            children: [
              Positioned.fill(
                child: DecoratedBox(
                  decoration: BoxDecoration(
                    color: WatchTheme.borderSubtle,
                    borderRadius: BorderRadius.circular(2),
                  ),
                ),
              ),
              Positioned(
                left: left,
                width: thumbW,
                top: 0,
                bottom: 0,
                child: DecoratedBox(
                  decoration: BoxDecoration(
                    color: color.withValues(alpha: 0.72),
                    borderRadius: BorderRadius.circular(2),
                  ),
                ),
              ),
            ],
          );
        },
      ),
    );
  }
}

/// Horizontal drag recognizer that stays completely out of the Gesture Arena
/// unless [panEnabled] is true (i.e. the chart is zoomed in).
class _ConditionalHorizontalDragGestureRecognizer
    extends HorizontalDragGestureRecognizer {
  _ConditionalHorizontalDragGestureRecognizer({super.debugOwner});

  bool panEnabled = false;

  @override
  bool isPointerAllowed(PointerEvent event) {
    if (!panEnabled) return false;
    return super.isPointerAllowed(event);
  }
}

/// Multi-touch pinch recognizer that never claims 1-finger gestures (allowing
/// vertical `ListView` scrolling, horizontal panning, and long-press scrub to
/// run unhindered), and claims the Gesture Arena immediately once 2 fingers
/// touch the chart.
class _ChartPinchGestureRecognizer extends OneSequenceGestureRecognizer {
  _ChartPinchGestureRecognizer({super.debugOwner});

  bool zoomEnabled = true;
  void Function(double focalX, double spanPx)? onPinchStart;
  void Function(double focalX, double spanPx)? onPinchUpdate;
  VoidCallback? onPinchEnd;

  final Map<int, Offset> _pointers = <int, Offset>{};
  bool _hasAccepted = false;
  bool _pinchActive = false;

  @override
  String get debugDescription => 'chart pinch';

  @override
  bool isPointerAllowed(PointerDownEvent event) {
    if (!zoomEnabled) return false;
    return super.isPointerAllowed(event);
  }

  @override
  void addAllowedPointer(PointerDownEvent event) {
    super.addAllowedPointer(event);
    _pointers[event.pointer] = event.localPosition;
    if (_pointers.length >= 2) {
      _hasAccepted = true;
      resolve(GestureDisposition.accepted);
      if (!_pinchActive) {
        _pinchActive = true;
        final m = _computeMetrics();
        onPinchStart?.call(m.focalX, m.spanPx);
      }
    }
  }

  @override
  void handleEvent(PointerEvent event) {
    if (!_pointers.containsKey(event.pointer)) return;

    if (event is PointerMoveEvent) {
      _pointers[event.pointer] = event.localPosition;
      if (_pinchActive && _pointers.length >= 2) {
        final m = _computeMetrics();
        onPinchUpdate?.call(m.focalX, m.spanPx);
      }
    } else if (event is PointerUpEvent || event is PointerCancelEvent) {
      _pointers.remove(event.pointer);
      if (_pinchActive && _pointers.length < 2) {
        _pinchActive = false;
        onPinchEnd?.call();
      }
      if (!_hasAccepted && _pointers.isEmpty) {
        resolve(GestureDisposition.rejected);
      } else {
        stopTrackingPointer(event.pointer);
      }
    }
  }

  @override
  void acceptGesture(int pointer) {
    // Pinch only engages once 2+ pointers are down (handled in addAllowedPointer).
  }

  @override
  void rejectGesture(int pointer) {
    _pointers.remove(pointer);
    if (_pinchActive && _pointers.length < 2) {
      _pinchActive = false;
      onPinchEnd?.call();
    }
    stopTrackingPointer(pointer);
  }

  @override
  void didStopTrackingLastPointer(int pointer) {
    if (_pinchActive) {
      _pinchActive = false;
      onPinchEnd?.call();
    }
    _hasAccepted = false;
    _pointers.clear();
  }

  ({double focalX, double spanPx}) _computeMetrics() {
    final pts = _pointers.values.toList(growable: false);
    final a = pts[0];
    final b = pts[1];
    return (
      focalX: (a.dx + b.dx) * 0.5,
      spanPx: (a - b).distance,
    );
  }
}
