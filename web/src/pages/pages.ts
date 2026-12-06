// The site's pages in presentation order: the header links and the arrow-key navigation follow it.
export interface PageInfo {
  path: string;
  title: string;
}

export const PAGES: readonly PageInfo[] = [
  { path: '/', title: 'Live render' },
  { path: '/journey', title: 'Journey' },
  { path: '/references', title: 'References' },
];
