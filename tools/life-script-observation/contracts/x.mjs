export default {
  post: (url, handle, start, end) => url.hostname === 'api.x.com'
    && url.pathname === '/2/tweets/search/all'
    && url.searchParams.get('query') === `from:${handle} -is:retweet`
    && Date.parse(url.searchParams.get('start_time')) === start
    && Date.parse(url.searchParams.get('end_time')) === end,
};
