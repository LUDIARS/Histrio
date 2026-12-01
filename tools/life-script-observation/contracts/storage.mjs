export default {
  post: (row) => /^u_\d{6,}$/.test(row.id) && !('url' in row) && !('externalId' in row),
};
