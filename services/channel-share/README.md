# Channel share service

This optional Cloudflare Worker stores the encrypted channel payloads for
short links. GitHub Pages continues to serve H9 Toolbox. The Programmer can
create and open self-contained links without a short-link service.

The Programmer encrypts the compressed payload in the browser using AES-GCM.
The Worker receives the encoded ciphertext and assigns a random ID. The full
short link separately carries the decryption key in its URL fragment. Anyone
with that link can read the shared channels. The recipient can review the
channel list before merging it.

## HTTP API

| Method and path | Result |
| --- | --- |
| `POST /v1/shares` | Accepts the opaque unpadded base64url payload as `text/plain`, up to 49,192 characters. Returns `201` with JSON `{"id":"…"}`. |
| `GET /v1/shares/<id>` | Returns the original payload as `text/plain`. Missing and expired shares return `404`. |

IDs are 128-bit random values represented by 22 unpadded base64url characters.
KV expires each share after 30 days. A new share may take time to become
visible across all Cloudflare locations. Responses use `Cache-Control: no-store`.
The API has no listing route and does not log payloads. An allowed origin is
required to create a share. Direct reads also work with tools that omit `Origin`.

## Configure the optional service

From this directory, copy `wrangler.example.toml` to the ignored `wrangler.toml`.
Create a Cloudflare KV namespace with `npx wrangler kv namespace create CHANNEL_SHARES`
and put its ID in the config. The template uses `share.h9toolbox.com` as the
custom domain and allows `https://h9toolbox.com` and `https://dev.h9toolbox.com`.
Point both sites at the same Worker and namespace so a share ID resolves on
either host. For other test deployments, use exact Programmer origins in the
comma-separated `ALLOWED_ORIGINS` list. Add an edge rate limit to
`POST /v1/shares` for a public deployment.

Deploy using `npx wrangler deploy --config wrangler.toml`. Set the Programmer's
`h9-channel-share-api` meta value to the HTTPS origin of that Worker and allow
it in the Programmer's `connect-src` policy. Leave the meta value empty to
use only self-contained links.

Run the simulated KV tests from the repository root with
`node --test services/channel-share/worker.test.mjs`.
