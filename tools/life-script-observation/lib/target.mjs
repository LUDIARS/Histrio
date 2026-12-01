import { contract } from '../contract-runtime.mjs'; /* augur-inject:import:0cb52c06 */
import augurContract_1d758d66 from '../contracts/target.mjs'; /* augur-inject:contract-predicate:4ef388f7 */
export function targetSummary(labels, axis) {
  const byId = new Map();
  const field = 'target_' + axis;
  for (const label of labels) {
    if (!label[axis] || label[axis] === 'none') continue;
    const target = Object.hasOwn(label, field) ? label[field] : label.target;
    if (target !== 'work' && target !== 'self') continue;
    if (!byId.has(label.id)) byId.set(label.id, new Set());
    byId.get(label.id).add(target);
  }
  let n = 0, work = 0;
  for (const targets of byId.values()) {
    if (targets.size !== 1) continue;
    n++;
    if (targets.has('work')) work++;
  }
  return { n, work: n ? work / n : null, conflicts: byId.size - n };
}
// @ts-expect-error augur-inject
targetSummary = contract(targetSummary, { ...augurContract_1d758d66, contractId: 'C-21', mode: 'observe', sample: 1, where: 'lib/target.mjs:1', rule: 'contract-wrap', id: '1d758d66' }); /* augur-inject:contract-wrap:1d758d66 */
