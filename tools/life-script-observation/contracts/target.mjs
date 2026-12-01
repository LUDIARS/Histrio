export default {
  post: (summary, labels) => summary.n <= new Set(labels.map((label) => label.id)).size
    && (summary.work === null ? summary.n === 0 : summary.work >= 0 && summary.work <= 1),
};
