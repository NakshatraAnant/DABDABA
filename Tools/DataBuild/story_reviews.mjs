#!/usr/bin/env node
// Prints the review state of every history chapter and the script hash a reviewer signs.
// Usage: node Tools/DataBuild/story_reviews.mjs
import { loadSources } from './build.mjs';
import { chapterHash, isApproved } from './validate_campaign.mjs';

const sources = loadSources();
for (const r of sources['campaign_reviews.json'].reviews) {
  const hash = chapterHash(sources, r.id);
  const m = sources['campaign.json'].missions.find((x) => x.id === r.id);
  const current = r.sign_offs.filter((s) => s.script_hash === hash).length;
  console.log(`${r.id.padEnd(18)} hash ${hash}  signed ${current}/${r.sign_offs_required}  community ${r.community_reading}  legal ${r.legal_check}  ${isApproved(r, hash) ? 'APPROVED' : m.playable ? 'NOT APPROVED: cannot ship' : 'outline'}`);
}
