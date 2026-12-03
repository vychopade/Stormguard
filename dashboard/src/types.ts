// Telemetry schema produced by core/src/telemetry.cpp (snapshot_json / event_json).
export type Mode = 'normal' | 'caution' | 'restricted' | 'degraded' | 'severe' | 'safe_stop' | 'estop';
export type Hazard = 'clear' | 'wet' | 'frost_risk' | 'icing_possible' | 'icing_likely';
export type Health = 'ok' | 'suspect' | 'stale' | 'invalid' | 'missing';
export type Source = 'simulation' | 'hardware' | 'replay';

export interface Summary { n: number; min: number; p50: number; p95: number; p99: number; max: number; mean: number }

export interface Factor { code: string; label: string; value: number; unit: string; contribution: number; provenance: 'measured' | 'derived' | 'forecast' | 'system' }

export interface ChannelT {
  id: string; unit: string; value: number | null; health: Health; age_ms: number | null;
  accepted: number; rejected_spike: number; rejected_range: number; invalid: number;
}

export interface Telemetry {
  type: 'telemetry';
  t: number;
  cycle: number;
  source: Source;
  runtime: { platform: string; process: string; scenario: string; sched: string };
  mode: { active: Mode; reason: string; since: number; pending: Mode; recovery_remaining_s: number };
  hazard: {
    class: Hazard; risk: number; confidence: number; recommended: Mode;
    awareness_degraded: boolean; icing_predicted: boolean;
    surface_c: number | null; surface_disagree: boolean; dew_point_c: number | null;
    wetness: number | null; wet: boolean; trend_c_per_min: number | null; time_to_freeze_s: number | null;
    moisture: number; cold: number; explanation: string; factors: Factor[];
    ir_correction_c?: number; freeze_observed?: boolean; freeze_plateau?: boolean; conductivity_drop?: number;
  };
  channels: ChannelT[];
  vehicle: {
    demand_rpm: number; cap_rpm: number; setpoint_rpm: number; measured_rpm: number;
    pwm_cmd: number; pwm_applied: number; motor_enable: boolean; motor_power: boolean; estop: boolean; mcu_failsafe: boolean;
    driver_fault?: boolean; motor_current_a?: number | null;
  };
  forecast: { valid: boolean; age_s?: number; issued_unix?: number; precip_prob_1h?: number; precip_mm_1h?: number; temp_min_3h_c?: number; freezing_precip?: boolean; alert_level?: number; from_cache?: boolean };
  link: { alive: boolean; age_ms: number | null; frames_ok: number; crc_errors: number; framing_errors: number; seq_gaps: number; losses: number; last_loss_detect_ms: number };
  timing: {
    measured: boolean; cycles: number; deadline_us: number; deadline_misses: number;
    jitter_us: Summary; wake_latency_us: Summary; exec_us: Summary; sensor_to_decision_us: Summary; decision_to_tx_us: Summary; link_rtt_us: Summary;
  };
  event_next: number;
}

export interface EventT { type: 'event'; seq: number; t: number; severity: 'info' | 'warning' | 'critical'; code: string; text: string; source: Source }

export interface Gateway {
  type: 'gateway';
  runtime: string;
  runtime_connected: boolean;
  weather: { provider: string; state: 'idle' | 'ok' | 'cached' | 'stale' | 'failed' | 'disabled'; last_ok_unix: number | null; last_error: string | null; from_cache: boolean };
  forecast: null | { precip_prob_1h: number; precip_mm_1h: number; temp_min_3h_c: number | null; freezing_precip: boolean; precip_kind: string; current_temp_c: number | null; fetched_unix: number };
}
