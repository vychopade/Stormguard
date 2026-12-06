// Telemetry schema produced by core/src/telemetry.cpp (snapshot_json / event_json).
export type Mode = 'normal' | 'caution' | 'restricted' | 'degraded' | 'severe' | 'safe_stop' | 'estop';
export type Hazard = 'clear' | 'wet' | 'frost_risk' | 'icing_possible' | 'icing_likely';
export type Health = 'ok' | 'suspect' | 'stale' | 'invalid' | 'missing';
export type Source = 'simulation' | 'hardware' | 'replay' | 'simcar';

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
    ir_correction_c?: number; lag_comp_c?: number; freeze_observed?: boolean; freeze_plateau?: boolean; conductivity_drop?: number;
  };
  channels: ChannelT[];
  vehicle: {
    demand_rpm: number; cap_rpm: number; setpoint_rpm: number; measured_rpm: number;
    pwm_cmd: number; pwm_applied: number; motor_enable: boolean; motor_power: boolean; estop: boolean; mcu_failsafe: boolean;
    driver_fault?: boolean; motor_current_a?: number | null;
  };
  envelope?: Envelope;
  car?: Car;
  drive?: Drive;
  forecast: { valid: boolean; age_s?: number; issued_unix?: number; precip_prob_1h?: number; precip_mm_1h?: number; temp_min_3h_c?: number; freezing_precip?: boolean; alert_level?: number; from_cache?: boolean };
  link: { alive: boolean; age_ms: number | null; frames_ok: number; crc_errors: number; framing_errors: number; seq_gaps: number; losses: number; last_loss_detect_ms: number };
  timing: {
    measured: boolean; cycles: number; deadline_us: number; deadline_misses: number;
    jitter_us: Summary; wake_latency_us: Summary; exec_us: Summary; sensor_to_decision_us: Summary; decision_to_tx_us: Summary; link_rtt_us: Summary;
    cpu_us?: Summary; skipped_slots?: number; timer_rephases?: number; process_cpu_pct?: number | null;
  };
  event_next: number;
}

export interface Envelope {
  enabled: boolean; policy: 'predictive' | 'reactive' | string;
  mu_assumed: number; mu_now: number; speed_scale: number; accel_scale: number;
  cap_rpm: number; accel_rpm_s: number; lookahead_penalty: number; uncertainty_penalty: number; driver: string;
}

/** Present only when the runtime runs the car profile (core/src/telemetry.cpp). */
export interface Car {
  line: { valid: boolean; seen: boolean; position: number; darkness: number[]; lost: boolean; missing_ms: number; stand_test?: boolean };
  range_m: number | null; obstacle_hold: boolean; range_fallback: boolean; obstacle_cap_rpm: number | null;
  stop_distance_m: number; free_m: number | null; forward_demand_rpm: number; steer_rpm: number; limiter: string;
  left_rpm: number; right_rpm: number; pwm_left: number; pwm_right: number; pwm_applied_left: number; pwm_applied_right: number;
  speed_mps: number; odometer_m: number; motor_no_power: boolean; motor_timeout: boolean; vbat_v: number | null;
  rwu: { alive: boolean; age_ms: number | null; frames: number; seq_gaps: number; losses: number };
  lat_accel_mps2?: number; lat_limit_mps2?: number; line_search?: boolean;
}

export type DriveMode = 'stopped' | 'manual' | 'auto';
/** Operating mode, arming and the restriction line (car profile, core/src/operator.cpp). */
export interface Drive {
  mode: DriveMode; armed: boolean; latch: string;
  throttle: number; turn: number; speed: number; deadman_released: boolean; manual_age_ms: number | null;
  arms: number; latches: number; rejected: number;
  requested_rpm: number; permitted_rpm: number; requested_pct: number; permitted_pct: number;
  binding: string; restriction: string;
}

export interface EventT { type: 'event'; seq: number; t: number; severity: 'info' | 'warning' | 'critical'; code: string; text: string; source: Source }

export interface ProcRow { name: string; pid: number; restarts: number; hangs: number; critical: boolean; up_s: number | null; heartbeat_age_ms: number | null; recovery_ms?: number | null; last_exit: string | null }
/** sg-supervisor's process table, sent by sg-telemetryd on QNX at 2 Hz. */
export interface Processes { type: 'processes'; supervisor: boolean; run_as_uid?: number; procs?: ProcRow[] }

export interface Gateway {
  type: 'gateway';
  runtime: string;
  runtime_connected: boolean;
  weather: { provider: string; state: 'idle' | 'ok' | 'cached' | 'stale' | 'failed' | 'disabled'; last_ok_unix: number | null; last_error: string | null; from_cache: boolean };
  rwu?: null | { device: string; target: string; serial_open: boolean; connected: boolean; frames_in: number; frames_sent: number; dropped: number };
  forecast: null | { precip_prob_1h: number; precip_mm_1h: number; temp_min_3h_c: number | null; freezing_precip: boolean; precip_kind: string; current_temp_c: number | null; fetched_unix: number };
}
