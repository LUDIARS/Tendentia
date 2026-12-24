// 取得元ごとの見本を、Node 版 (src/trend/sources) を実際に動かして作る。通信はせず、下の応答を返す。
//   node native/tools/generate_source_golden.mjs [zod と fast-xml-parser の置き場所 (既定はこのリポジトリ)]
// 出力 (tests/trend_source/golden/sources.json) はコミットする。中身は全部作り話
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { nativeDir, openNodeEdition } from './node_edition.mjs';

const { fetchTrendSource } = await openNodeEdition(process.argv[2])('sources/fetch-source');
const NOW = new Date('2026-10-14T01:00:00.000Z');
const FEED = 'https://feed.example/rss';
const feed = (name, xml, limit = 10) => ({ name, kind: 'rss', url: FEED, limit, pages: { [FEED]: xml } });
const channel = (items) => `<?xml version="1.0" encoding="UTF-8"?><rss version="2.0"><channel><title>見本</title>${items}</channel></rss>`;
const json = (value) => JSON.stringify(value);

const APPLE = 'https://rss.marketingtools.apple.com/api/v2/jp/music/most-played/50/songs.json';
const WIKI = 'https://ja.wikipedia.org';
const wikiPage = (day) => `https://wikimedia.org/api/rest_v1/metrics/pageviews/top/ja.wikipedia/all-access/2026/10/${day}`;
const ANILIST = 'https://graphql.anilist.co';
const HN = 'https://hacker-news.firebaseio.com/v0';
const NAROU = 'https://api.syosetu.com/novelapi/api/?order=weeklypoint&lim=5&lim=6';
const narouRequest = (order, lim) => `https://api.syosetu.com/novelapi/api/?order=${order}&lim=${lim}&out=json&of=t-n-w-dp-wp-mp-gp`;

const CASES = [
  feed('Google トレンド', channel(`
    <item><title>見本の話題</title><ht:approx_traffic>1000+</ht:approx_traffic><link>https://feed.example/self</link>
      <ht:news_item><ht:news_item_title>記事</ht:news_item_title><ht:news_item_url>https://news.example/a?x=1&amp;y=2</ht:news_item_url></ht:news_item>
      <ht:news_item><ht:news_item_url>https://news.example/b</ht:news_item_url></ht:news_item></item>
    <item><title>記事なし</title><ht:approx_traffic>500+</ht:approx_traffic><link>https://feed.example/self</link></item>`)),
  feed('はてブの RDF', `<rdf:RDF xmlns:rdf="x"><channel rdf:about="y"><title>&#x306F;</title></channel>
    <item rdf:about="1"><title>&#x30B2;&#x30FC;&#x30E0; &amp; &#x30A2;&#12491;&#x30E1; &amp;lt;b&amp;gt; &unknown; &#xFFFFFF;</title><link>https://a.example/1</link><hatena:bookmarkcount>321</hatena:bookmarkcount></item>
    <item rdf:about="2"><title>  二件目\n  の 題 </title><link>javascript:alert(1)</link></item></rdf:RDF>`),
  feed('Atom', `<feed xmlns="http://www.w3.org/2005/Atom">
    <entry><title type="html">Top post</title><link rel="self" href="https://a.example/self"/><link rel="alternate" href="https://a.example/1"/></entry>
    <entry><title><![CDATA[Second <b>post</b> < 3 <> x]]></title><link href="https://a.example/2?a=1&amp;b=2"/></entry>
    <entry><title>文だけのリンク</title><link>https://a.example/3</link></entry>
    <entry><title>self だけ</title><link rel="self" href="https://a.example/4"/></entry>
    <entry><title></title><link href="https://a.example/5"/></entry></feed>`),
  feed('件数で切る', channel(Array.from({ length: 5 }, (_, i) => `<item><title>題 ${i}</title><link>https://a.example/${i}</link></item>`).join('')), 3),
  feed('項目 1 件と長い題', channel(`<item><title>${'長'.repeat(298)}😀</title><title>二つめ</title><link>https://日本語.example/パス</link></item>`)),
  feed('同じ名前の入れ物が 2 つ', '<rss><channel><item><title>a</title><link>b</link></item></channel><channel/></rss>'),
  feed('文だけの項目', channel('<item>文だけ</item><item><title>ある</title></item>')),
  feed('空の入れ物', '<rss><channel></channel></rss>'),
  feed('HTML', '<html><body/></html>'),
  feed('壊れた XML', '<rss><channel><item><title>a</title'),
  feed('空の応答', ''),
  { name: 'Apple', kind: 'apple_top', url: APPLE, limit: 10, pages: { [APPLE]: json({ feed: { results: [
    { name: ' 見本の曲 ', artistName: '見本の人', url: 'https://music.example/1' }, { name: '', artistName: 'x' }, { name: 5 }, null,
    { name: '二曲目', artistName: ' ', url: 'http://music.example/2' }] } }) } },
  { name: 'Apple の形が違う', kind: 'apple_top', url: APPLE, limit: 10, pages: { [APPLE]: '{}' } },
  { name: 'Apple が JSON でない', kind: 'apple_top', url: APPLE, limit: 10, pages: { [APPLE]: '<html>' } },
  { name: 'Wikipedia', kind: 'wikipedia_top', url: WIKI, limit: 3, pages: { [wikiPage(13)]: json({ items: [{ articles: [
    { article: 'メインページ', views: 600000 }, { article: '見本の_項目!(1)', views: 1335210 }, { article: '特別:検索', views: 7 }, { article: '-' },
    { article: 'New_York', views: 1000 }, { article: '閲覧数なし' }, { article: '四件目', views: 1 }] }] }) } },
  { name: 'Wikipedia の前日が無い', kind: 'wikipedia_top', url: WIKI, limit: 3, pages: {
    [wikiPage(13)]: { error: 'HTTP 404 ' }, [wikiPage(12)]: json({ items: [{ articles: [{ article: 'A', views: 999 }] }] }) } },
  { name: 'Wikipedia が 2 日とも無い', kind: 'wikipedia_top', url: WIKI, limit: 3, pages: { [wikiPage(13)]: { error: 'HTTP 404 ' }, [wikiPage(12)]: { error: 'HTTP 404 Not Found' } } },
  { name: 'Wikipedia が 500', kind: 'wikipedia_top', url: WIKI, limit: 3, pages: { [wikiPage(13)]: { error: 'HTTP 500 ' } } },
  { name: 'Wikipedia の形が違う', kind: 'wikipedia_top', url: WIKI, limit: 3, pages: { [wikiPage(13)]: '{"items":[]}' } },
  { name: 'AniList', kind: 'anilist_anime', url: 'https://anilist.co/x', limit: 99, pages: { [ANILIST]: json({ data: { Page: { media: [
    { title: { native: '見本の作品', romaji: 'Mihon', english: 'Sample' }, siteUrl: 'https://anilist.co/anime/1', trending: 120 },
    { title: { native: '題だけ', romaji: 'Romaji' }, trending: 1.5 }, { title: { romaji: 'Only Romaji', english: 'E' }, siteUrl: 'https://evil.example/x' }, {}, null] } } }) } },
  { name: 'AniList の失敗', kind: 'anilist_manga', url: 'https://anilist.co/x', limit: 0, pages: { [ANILIST]: json({ errors: [{ message: 'Too Many Requests' }] }) } },
  { name: 'AniList の失敗 (文なし)', kind: 'anilist_manga', url: 'https://anilist.co/x', limit: 5, pages: { [ANILIST]: json({ errors: [{}] }) } },
  { name: 'Hacker News', kind: 'hn_top', url: 'https://news.ycombinator.com', limit: 5, pages: {
    [`${HN}/topstories.json`]: '[3, "x", 1, 2.5, 4, 5, 6, 7]',
    [`${HN}/item/3.json`]: json({ id: 3, title: ' Show HN: X ', url: 'https://x.example', score: 120, descendants: 30 }),
    [`${HN}/item/1.json`]: json({ id: 1, title: 'Ask HN: Y', url: 'ftp://y.example', score: 5 }),
    [`${HN}/item/4.json`]: 'null', [`${HN}/item/5.json`]: { error: 'HTTP 500 ' }, [`${HN}/item/6.json`]: json({ title: '番号なし', descendants: 0 }) } },
  { name: 'Hacker News の形が違う', kind: 'hn_top', url: 'https://news.ycombinator.com', limit: 5, pages: { [`${HN}/topstories.json`]: '{}' } },
  { name: '小説家になろう', kind: 'narou_ranking', url: NAROU, limit: 80, pages: { [narouRequest('weeklypoint', 50)]: json([{ allcount: 9 },
    { title: '見本の小説', ncode: 'N1234AB', writer: '見本の作者', weekly_point: 12345 }, { title: '二作目', ncode: '../x', writer: '', weekly_point: '7' }, [], 5]) } },
  { name: '小説家になろう (既定の順)', kind: 'narou_ranking', url: 'https://api.syosetu.com/novelapi/api/', limit: 2,
    pages: { 'https://api.syosetu.com/novelapi/api/?out=json&of=t-n-w-dp-wp-mp-gp&lim=2&order=dailypoint': json([{ title: 'a', daily_point: 0 }]) } },
  { name: '小説家になろうではない URL', kind: 'narou_ranking', url: 'https://other.example/', limit: 2, pages: {} },
];

const golden = [];
for (const { name, kind, url, limit, pages } of CASES) {
  const requests = [];
  const answer = async (address) => {
    const page = pages[address] ?? { error: 'HTTP 404 ' };
    if (typeof page === 'object') throw new Error(page.error);
    return page;
  };
  const source = { id: 's', name: 'S', genre: 'general', kind, url, enabled: true };
  const expected = await fetchTrendSource(source, limit, {
    now: NOW,
    get: (address, accept) => { requests.push(['GET', address, accept]); return answer(address); },
    post: (address, body) => { requests.push(['POST', address, body]); return answer(address); },
  }).then((items) => ({ items }), (error) => ({ error: error.message }));
  golden.push(JSON.stringify({ name, kind, url, limit, pages, requests, expected }));
}
writeFileSync(join(nativeDir, 'tests', 'trend_source', 'golden', 'sources.json'), `[\n${golden.join(',\n')}\n]\n`);
console.log(`${golden.length} cases`);
