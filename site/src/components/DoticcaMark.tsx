import { useId } from "react";

/**
 * Doticca mark (three rings, two gaps), monochrome via currentColor.
 * Vector traced from doticca.com icons/doticca-logo.png; same mark as mnemon.doticca.com and doticca.com.
 */
export function DoticcaMark({ size = 16, className }: { size?: number; className?: string }) {
  const mask = `doticca-gaps-${useId().replace(/:/g, "")}`;
  return (
    <svg
      width={size}
      height={size}
      viewBox="0 0 800 800"
      fill="none"
      aria-hidden="true"
      focusable="false"
      className={className}
    >
      <defs>
        <mask id={mask} maskUnits="userSpaceOnUse" x="0" y="0" width="800" height="800">
          <rect width="800" height="800" fill="white" />
          <rect x="0" y="353" width="115" height="84" fill="black" />
          <rect x="357" y="520" width="86" height="175" fill="black" />
        </mask>
      </defs>
      <g stroke="currentColor" mask={`url(#${mask})`}>
        <circle cx="400" cy="400" r="341" strokeWidth="54" />
        <circle cx="400" cy="400" r="249.5" strokeWidth="49" />
      </g>
      <circle cx="400" cy="400" r="128" stroke="currentColor" strokeWidth="79" />
    </svg>
  );
}
