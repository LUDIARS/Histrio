export default {
  post: (url, app, languages) => {
    const input = JSON.parse(url.searchParams.get('input_json'));
    return url.hostname === 'api.steampowered.com'
      && url.pathname === '/IUserReviewsService/GetAppReviews/v1/'
      && input.appid === app && JSON.stringify(input.languages) === JSON.stringify(languages);
  },
};
