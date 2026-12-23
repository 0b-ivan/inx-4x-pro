import assert from "node:assert/strict";
import test from "node:test";

import * as art from "../../server/read-bridge/src/article.js";
import { composeHave, baseString, quote, signature } from "../../server/read-bridge/src/instapaper.js";
import { sanitizeHave } from "../../server/read-bridge/src/engine.js";

const RFC_PARAMS = [["b5", "=%3D"], ["a3", "a"], ["c@", ""], ["a2", "r b"], ["c2", ""], ["a3", "2 q"], ["oauth_consumer_key", "9djdj82h48djs9d2"], ["oauth_token", "kkk9d7dh3k39sjv7"], ["oauth_signature_method", "HMAC-SHA1"], ["oauth_timestamp", "137131201"], ["oauth_nonce", "7d8f3e4a"]];
const RFC_BASE =
  "POST&http%3A%2F%2Fexample.com%2Frequest&a2%3Dr%2520b%26a3%3D2%2520q%26a3%3Da%26b5%3D%253D%25253D%26c%2540%3D%26c2%3D%26oauth_consumer_key%3D9djdj82h48djs9d2%26oauth_nonce%3D7d8f3e4a%26oauth_signature_method%3DHMAC-SHA1%26oauth_timestamp%3D137131201%26oauth_token%3Dkkk9d7dh3k39sjv7";

test("OAuth: Basisstring und Signatur nach RFC 5849", async () => {
  const url = "http://example.com/request";
  assert.equal(baseString("POST", url, RFC_PARAMS), RFC_BASE);
  // Der im RFC gedruckte Wert ist ein bekanntes Erratum; dieser ist mit openssl geprüft.
  assert.equal(await signature("POST", url, RFC_PARAMS, "j49sk3j29djd", "dh893hdasih9"), "r6/TJjbCOr97/+UU0NsvSne7s5g=");
  assert.equal(quote("~-._aZ09 /!*'()"), "~-._aZ09%20%2F%21%2A%27%28%29");
});

test("have-String und Uhr-Regel", () => {
  const entries = [
    { id: 1, hash: "AAAA", progress: 0.5, progressAt: 1288584076 },
    { id: 2, hash: "BBBB", progress: 0, progressAt: 0 },
    { id: 3, hash: "", progress: 0.9, progressAt: 5 },
    { id: "nonsense" },
  ];
  assert.equal(composeHave(sanitizeHave(entries, 1288584076)), "1:AAAA:0.500:1288584076,2:BBBB,3");
  assert.equal(composeHave(sanitizeHave([{ id: 4, hash: "C", progress: 1, progressAt: 999999 }], 0)), "4:C");
});

test("Blöcke und Inline-Tags", () => {
  const cases = [
    ["<p>One.</p><p>Two.</p>", "One.\n\nTwo."],
    ["<p>A <em>strong</em> <a href=x>link</a> here.</p>", "A strong link here."],
    ["<h2>Title</h2><p>Body.</p>", "Title\n\nBody."],
    ["<ul><li>One</li><li>Two</li></ul>", "- One\n\n- Two"],
    ["<p>Line one<br>line two</p>", "Line one line two"],
    ["<pre>def f():\n    return 1</pre>", "def f():\n    return 1"],
    ["<p>Text</p><script>var x='<p>';</script><style>p{}</style>", "Text"],
    ["<p>Text</p><figure><img src=x><figcaption>Cap</figcaption></figure>", "Text"],
    ["<p></p><p>Only</p><p>  </p>", "Only"],
    ["<p>It&rsquo;s a &ldquo;quote&rdquo; &mdash; really&hellip;</p>", "It's a \"quote\" -- really..."],
    ["<p>a&nbsp;b caf&eacute; na&iuml;ve &#150;</p>", "a b café naïve -"],
    ["<p>unclosed", "unclosed"],
    ["<p>a</div></p>", "a"],
  ];
  for (const [markup, want] of cases) assert.equal(art.flatten(markup), want, markup);
});

test("Darstellbarkeit, Lesezeit, Domain, Titel", () => {
  const english = "The quick brown fox jumps over the lazy dog. ".repeat(10);
  assert.equal(art.convert(`<p>${english}</p>`).words, 90);
  assert.equal(art.convert(`<p>${"我有一百块钱。".repeat(30)}</p>`).renderable, false);
  assert.throws(() => art.convert("<p>Nope.</p>"), art.Unconvertible);
  assert.equal(art.readingMinutes(0), 1);
  assert.equal(art.readingMinutes(2200), 10);
  assert.equal(art.domainOf("https://www.example.com/a/b?c=d"), "example.com");
  assert.equal(art.domainOf("instapaper://private-content/abc"), "saved by email");
  assert.equal(art.cleanTitle("A\tTom &amp; It&rsquo;s"), "A Tom & It's");
});
