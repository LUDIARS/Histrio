import { createHash } from 'node:crypto';

export function observationPartition(rows, partition, seed) {
  if (partition === 'all') return rows;
  if (partition !== 'development' && partition !== 'evaluation') {
    throw new Error('--partition は all、development、evaluation のいずれかです');
  }
  return rows.filter(({ author }) => {
    if (!author) throw new Error('投稿者 ID がないため、投稿者単位で分割できません');
    const bucket = createHash('sha256').update(`${seed}:${author}`).digest()[0];
    return (bucket < 128) === (partition === 'development');
  });
}
