// Camp of Coffee branches (places from Last (1).docx).
export const BRANCH_NAMES: Record<string, string> = {
  'branch-1': 'Camp 1 – National Highway, San Pedro, Laguna',
  'branch-2': 'Camp 2 – Chrysanthemum, San Pedro, Laguna',
  'branch-3': 'Camp 3 – National Highway, Biñan, Laguna',
  'branch-4': 'Camp 4 – Magsaysay, San Pedro, Laguna',
};
export const branchName = (id?: string | null) =>
  !id ? 'Unassigned' : BRANCH_NAMES[id] ?? id.replace('branch-', 'Branch ').replace('terminal-', 'Terminal ');
// "Camp 1" and "National Highway, San Pedro, Laguna" shown on two lines in tight tables.
export const branchParts = (id?: string | null) => { const [short, place] = branchName(id).split(' – '); return {short, place}; };
