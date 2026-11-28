import Link from "next/link";
import { DoticcaMark } from "@/components/DoticcaMark";

export function SiteFooter() {
  return (
    <footer className="border-t border-line">
      <div className="mx-auto flex max-w-site flex-col gap-3 px-6 py-8 text-sm text-soft sm:flex-row sm:items-center sm:justify-between sm:px-10">
        <span className="flex flex-wrap items-center gap-x-2 gap-y-1">
          Phostide · MIT ·
          <a
            href="https://www.doticca.com"
            className="inline-flex items-center gap-1.5 transition-colors hover:text-white"
          >
            <DoticcaMark size={14} />
            by Doticca
          </a>
        </span>
        <nav aria-label="Footer" className="flex flex-wrap gap-5">
          <Link href="/docs" className="hover:text-white">
            Docs
          </Link>
          <Link href="/docs/faq" className="hover:text-white">
            FAQ
          </Link>
          <Link href="/docs/troubleshooting" className="hover:text-white">
            Troubleshooting
          </Link>
          <Link href="/docs/privacy" className="hover:text-white">
            Privacy
          </Link>
          <a href="/llms.txt" className="hover:text-white">
            llms.txt
          </a>
          <a
            href="https://github.com/teamdoticca/Phostide"
            className="hover:text-white"
            rel="noreferrer"
          >
            GitHub
          </a>
        </nav>
      </div>
    </footer>
  );
}
