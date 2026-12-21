// Package matcher implements lunar great-circle separation, time-interval
// agreement, and strict all-members clique grouping for Feature-93.
package matcher

import (
	"math"
	"sort"
	"time"
)

const MoonRadiusKm = 1737.4

// Config holds pairwise report-matching tolerances.
type Config struct {
	UncalibratedTimeTolSec  float64
	CalibratedTimeMarginSec float64
	PositionMarginKm        float64
	MaxPositionMatchKm      float64
}

// DefaultConfig returns the v1-draft matching tolerances verified in simulation.
func DefaultConfig() Config {
	return Config{
		UncalibratedTimeTolSec:  0.85,
		CalibratedTimeMarginSec: 0.10,
		PositionMarginKm:        6.0,
		MaxPositionMatchKm:      65.0,
	}
}

// ReportSummary carries the timing and lunar position fields used for matching.
type ReportSummary struct {
	StationID   string
	SiteGroup   string
	ObsID       string
	CaptureUTC  time.Time
	DurationMs  float64
	TimeErrorMs float64
	TimeBasis   string
	LatDeg      float64
	LonDeg      float64
	PosErrorKm  float64
	PeakSigma   float64
}

// EventCandidate represents an existing server event during matching.
type EventCandidate struct {
	EventID string
	Reports []ReportSummary
}

// Decision describes which existing event (if any) a report joins and which
// earlier events become symmetrically linked as ambiguous.
type Decision struct {
	MatchedEventID      string   // Empty => caller must create a new event
	RelatedEventIDs     []string // Symmetric links for the chosen/new event
	Ambiguous           bool
	NewlyLinkedExisting []string // Previously created events whose links grew
}

// LunarDistanceKm computes great-circle surface distance on the Moon in km.
func LunarDistanceKm(lat1Deg, lon1Deg, lat2Deg, lon2Deg float64) float64 {
	const toRad = math.Pi / 180.0
	p1, p2 := lat1Deg*toRad, lat2Deg*toRad
	dp := (lat2Deg - lat1Deg) * toRad
	dl := (lon2Deg - lon1Deg) * toRad
	sinP := math.Sin(dp / 2)
	sinL := math.Sin(dl / 2)
	a := sinP*sinP + math.Cos(p1)*math.Cos(p2)*sinL*sinL
	if a < 0 {
		a = 0
	}
	if a > 1 {
		a = 1
	}
	return 2.0 * MoonRadiusKm * math.Asin(math.Sqrt(a))
}

// ReportsAgree checks whether two reports agree in capture interval and lunar position.
func ReportsAgree(a, b ReportSummary, cfg Config) (ok bool, gapSec float64, distKm float64) {
	aStart := float64(a.CaptureUTC.UnixNano()) / 1e9
	aEnd := aStart + math.Max(0, a.DurationMs)/1000.0
	bStart := float64(b.CaptureUTC.UnixNano()) / 1e9
	bEnd := bStart + math.Max(0, b.DurationMs)/1000.0
	gapSec = math.Max(0, math.Max(aStart, bStart)-math.Min(aEnd, bEnd))

	uncalibrated := a.TimeBasis == "host_arrival_estimated" || b.TimeBasis == "host_arrival_estimated"
	baseTol := cfg.CalibratedTimeMarginSec
	if uncalibrated {
		baseTol = cfg.UncalibratedTimeTolSec
	}
	timeTol := math.Max(baseTol, (math.Max(0, a.TimeErrorMs)+math.Max(0, b.TimeErrorMs))/1000.0)

	distKm = LunarDistanceKm(a.LatDeg, a.LonDeg, b.LatDeg, b.LonDeg)
	posTol := math.Min(cfg.MaxPositionMatchKm, math.Max(0, a.PosErrorKm)+math.Max(0, b.PosErrorKm)+cfg.PositionMarginKm)
	return gapSec <= timeTol && distKm <= posTol, gapSec, distKm
}

// DecideEvent applies strict all-members clique matching with a deterministic
// tie-breaker and computes retroactive related_event_ids links.
func DecideEvent(rep ReportSummary, existing []EventCandidate, cfg Config) Decision {
	type scored struct {
		score   float64
		eventID string
	}
	var fullMatches []scored
	partialSet := make(map[string]struct{})

	for _, ev := range existing {
		if len(ev.Reports) == 0 {
			continue
		}
		agreesAll := true
		agreesAny := false
		sumScore := 0.0
		for _, member := range ev.Reports {
			ok, gap, dkm := ReportsAgree(rep, member, cfg)
			if ok {
				agreesAny = true
				sumScore += gap/0.5 + dkm/15.0
			} else {
				agreesAll = false
			}
		}
		if agreesAll {
			fullMatches = append(fullMatches, scored{
				score:   sumScore / float64(len(ev.Reports)),
				eventID: ev.EventID,
			})
		} else if agreesAny {
			partialSet[ev.EventID] = struct{}{}
		}
	}

	relatedSet := make(map[string]struct{}, len(partialSet)+len(fullMatches))
	for eid := range partialSet {
		relatedSet[eid] = struct{}{}
	}

	var dec Decision
	if len(fullMatches) > 0 {
		sort.Slice(fullMatches, func(i, j int) bool {
			if math.Abs(fullMatches[i].score-fullMatches[j].score) > 1e-9 {
				return fullMatches[i].score < fullMatches[j].score
			}
			return fullMatches[i].eventID < fullMatches[j].eventID
		})
		dec.MatchedEventID = fullMatches[0].eventID
		for _, other := range fullMatches[1:] {
			relatedSet[other.eventID] = struct{}{}
		}
	}

	if len(relatedSet) > 0 {
		dec.Ambiguous = true
		dec.RelatedEventIDs = make([]string, 0, len(relatedSet))
		for eid := range relatedSet {
			dec.RelatedEventIDs = append(dec.RelatedEventIDs, eid)
		}
		sort.Strings(dec.RelatedEventIDs)
		dec.NewlyLinkedExisting = append([]string(nil), dec.RelatedEventIDs...)
	}
	return dec
}
