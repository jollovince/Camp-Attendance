import {useEffect, useState} from 'react';
import {Moon, Sun} from 'lucide-react';

// Light/dark theme. The resolved theme is always written to <html data-theme>,
// so the CSS only needs [data-theme="dark"] rules. An explicit choice is remembered
// per browser; without one, the operating system preference is followed live.
type Theme = 'light' | 'dark';
const KEY = 'camp-theme';
const listeners = new Set<() => void>();
const media = typeof matchMedia === 'function' ? matchMedia('(prefers-color-scheme: dark)') : null;

function storedTheme(): Theme | null {
  try {
    const value = localStorage.getItem(KEY);
    return value === 'light' || value === 'dark' ? value : null;
  } catch {
    return null;
  }
}

function resolveTheme(): Theme {
  return storedTheme() ?? (media?.matches ? 'dark' : 'light');
}

export function applyTheme(theme: Theme = resolveTheme()) {
  document.documentElement.dataset.theme = theme;
  document.querySelector('meta[name="theme-color"]')?.setAttribute('content', theme === 'dark' ? '#14170e' : '#596135');
}

applyTheme();
media?.addEventListener?.('change', () => {
  if (storedTheme()) return;
  applyTheme();
  listeners.forEach(notify => notify());
});

export function ThemeToggle({className = ''}: {className?: string}) {
  const [theme, setTheme] = useState<Theme>(resolveTheme);
  useEffect(() => {
    const sync = () => setTheme(resolveTheme());
    listeners.add(sync);
    return () => { listeners.delete(sync); };
  }, []);
  const next: Theme = theme === 'dark' ? 'light' : 'dark';
  const choose = () => {
    try { localStorage.setItem(KEY, next); } catch { /* storage blocked: still switch for this visit */ }
    applyTheme(next);
    listeners.forEach(notify => notify());
  };
  return (
    <button type="button" className={`theme-toggle ${className}`.trim()} aria-label={`Switch to ${next} mode`} onClick={choose}>
      {theme === 'dark' ? <Sun size={18}/> : <Moon size={18}/>}
      {theme === 'dark' ? 'Light mode' : 'Dark mode'}
    </button>
  );
}
