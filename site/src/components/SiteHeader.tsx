import Link from "next/link";
import { DoticcaMark } from "@/components/DoticcaMark";

const nav = [
  { href: "/docs/install", label: "Install", match: "/docs/install" },
  { href: "/docs/themes", label: "Themes", match: "/docs/themes" },
  { href: "/docs/oled", label: "OLED notes", match: "/docs/oled" },
  { href: "/docs/compare", label: "Compare", match: "/docs/compare" },
  { href: "/docs", label: "Docs", match: "/docs" },
];

export function SiteHeader({ active }: { active?: string }) {
  return (
    <header className="sticky top-0 z-30 border-b border-line bg-black/90 backdrop-blur">
      <div className="mx-auto flex h-16 max-w-site items-center justify-between px-6 sm:px-10">
        <div className="flex shrink-0 items-center">
          <Link
            href="/"
            className="flex shrink-0 items-center gap-3 text-[15px] font-semibold text-zinc-100"
          >
            <img
              src="/phostide-mark.svg"
              alt=""
              width={28}
              height={28}
              className="h-7 w-7"
            />
            Phostide
          </Link>
          <a
            href="https://www.doticca.com"
            className="ml-3 hidden shrink-0 items-center gap-1.5 border-l border-line pl-3 text-[13px] font-medium text-soft transition-colors hover:text-white sm:inline-flex md:hidden lg:inline-flex"
          >
            <DoticcaMark size={14} />
            by Doticca
          </a>
        </div>
        <nav aria-label="Primary" className="hidden items-center gap-5 whitespace-nowrap text-sm text-soft md:flex lg:gap-8">
          {nav.map((item) => {
            const isActive = active === item.match;
            return (
              <Link
                key={item.href}
                href={item.href}
                className={
                  isActive ? "text-white" : "transition-colors hover:text-white"
                }
              >
                {item.label}
              </Link>
            );
          })}
        </nav>
        <div className="flex shrink-0 items-center gap-2 sm:gap-3">
          <a
            href="https://github.com/teamdoticca/Phostide"
            className="hidden px-3 py-2 text-sm text-soft transition-colors hover:text-white lg:inline"
            rel="noreferrer"
          >
            GitHub
          </a>
          <Link href="/docs/install#setup" className="btn-ember-sm">
            Download
          </Link>
        </div>
      </div>
    </header>
  );
}
