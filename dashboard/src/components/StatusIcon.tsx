// Shape-coded status glyphs so state never relies on colour alone:
// ok = check, warn = triangle, serious = diamond, crit = octagon, muted = dash.
import type { Status } from '../util';

export function StatusIcon({ status, size = 12 }: { status: Status; size?: number }) {
  const common = { width: size, height: size, viewBox: '0 0 12 12', 'aria-hidden': true, class: `st-${status}` } as const;
  switch (status) {
    case 'ok':
      return (
        <svg {...common}>
          <circle cx="6" cy="6" r="5.25" fill="none" stroke="currentColor" stroke-width="1.5" />
          <path d="M3.6 6.2l1.6 1.6 3.2-3.4" fill="none" stroke="currentColor" stroke-width="1.5" />
        </svg>
      );
    case 'warn':
      return (
        <svg {...common}>
          <path d="M6 1.2L11.2 10.6H0.8Z" fill="currentColor" />
          <path d="M6 4.4v3M6 8.4v1" stroke="var(--panel)" stroke-width="1.3" />
        </svg>
      );
    case 'serious':
      return (
        <svg {...common}>
          <path d="M6 0.6L11.4 6 6 11.4 0.6 6Z" fill="currentColor" />
          <path d="M6 3.4v3.2M6 7.6v1" stroke="var(--panel)" stroke-width="1.3" />
        </svg>
      );
    case 'crit':
      return (
        <svg {...common}>
          <path d="M3.6 0.6h4.8l3 3v4.8l-3 3H3.6l-3-3V3.6Z" fill="currentColor" />
          <path d="M4 4l4 4M8 4l-4 4" stroke="var(--panel)" stroke-width="1.4" />
        </svg>
      );
    default:
      return (
        <svg {...common}>
          <path d="M2.5 6h7" stroke="currentColor" stroke-width="1.5" />
        </svg>
      );
  }
}

// Nominal states are written out in plain text with no glyph, so the eye only
// lands on what needs attention. Anything else gets shape + colour + words.
export function StatusLabel({ status, children }: { status: Status; children: preact.ComponentChildren }) {
  if (status === 'ok' || status === 'muted') return <span class="quiet">{children}</span>;
  return (
    <span class={`health st-${status}`}>
      <StatusIcon status={status} />
      <span>{children}</span>
    </span>
  );
}
