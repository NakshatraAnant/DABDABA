#!/usr/bin/env node
// Server cost estimate (docs/02_Technical_design.md, "Running costs"). Planning numbers, not quotes.
// Usage: node server_cost.mjs                                  prints the four stages from the design
//        node server_cost.mjs --peak 500 [--hours 24] [--reserved]   one custom scenario

import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const PRICING = {
  cloudUsdPerVcpuMinute: 0.00115, // Edgegap cloud rate
  reservedHostUsdPerMonth: 280, // reserved bare-metal host, 12-month term
  reservedHostVcpu: 15,
  playersPerCityServer: 100,
  vcpuPerCityServer: 4, // "about 4 vCPU per 100-player city server (to be measured)"
  daysPerMonth: 30,
  usdToInr: 88,
};

/** City servers needed for a concurrent player count, with head room so a server is never planned 100% full. */
export function cityServersFor(peakPlayers, p = PRICING, headroom = 1.2) {
  if (peakPlayers <= 0) return 0;
  return Math.ceil((peakPlayers * headroom) / p.playersPerCityServer);
}

/** Cloud-only cost: servers run only for `hoursPerDay`. */
export function cloudMonthlyUsd(servers, hoursPerDay, p = PRICING) {
  return servers * p.vcpuPerCityServer * hoursPerDay * 60 * p.daysPerMonth * p.cloudUsdPerVcpuMinute;
}

/**
 * Reserved hosts carry the average load around the clock; cloud overflow covers the evening peak.
 * averageToPeak: average concurrency as a share of peak; peakHours: hours a day at peak.
 */
export function reservedPlan(peakPlayers, { averageToPeak = 0.6, peakHours = 4 } = {}, p = PRICING) {
  const serversPerHost = Math.floor(p.reservedHostVcpu / p.vcpuPerCityServer);
  const baseServers = cityServersFor(peakPlayers * averageToPeak, p);
  const hosts = Math.max(1, Math.ceil(baseServers / serversPerHost));
  const reservedCapacityServers = hosts * serversPerHost;
  const peakServers = cityServersFor(peakPlayers, p);
  const overflowServers = Math.max(0, peakServers - reservedCapacityServers);
  const overflowUsd = cloudMonthlyUsd(overflowServers, peakHours, p);
  return {
    hosts,
    serversPerHost,
    reservedCapacityServers,
    peakServers,
    overflowServers,
    monthlyUsd: hosts * p.reservedHostUsdPerMonth + overflowUsd,
  };
}

export const STAGES = [
  { name: 'Building and testing', peak: 20, mode: 'cloud', hoursPerDay: 4, designUsd: '~35', backendInr: '3,000-5,000' },
  { name: 'Closed test', peak: 200, mode: 'reserved', designUsd: '~280 (1 host, 3 city servers)', backendInr: '8,000-12,000' },
  { name: 'Soft launch', peak: 300, mode: 'reserved', designUsd: '300-400', backendInr: '15,000-25,000' },
  { name: 'Growth', peak: 1000, mode: 'reserved', designUsd: '1,100-1,400 (4 hosts + overflow)', backendInr: '30,000-50,000' },
];

export function estimateStage(stage, p = PRICING) {
  if (stage.mode === 'cloud') {
    const servers = Math.max(1, cityServersFor(stage.peak, p));
    return { servers, monthlyUsd: cloudMonthlyUsd(servers, stage.hoursPerDay, p) };
  }
  return reservedPlan(stage.peak, {}, p);
}

function main() {
  const args = process.argv.slice(2);
  const get = (flag, fallback) => {
    const i = args.indexOf(flag);
    return i >= 0 ? Number(args[i + 1]) : fallback;
  };
  const usd = (v) => `$${v.toFixed(0)}`;
  if (args.includes('--peak')) {
    const peak = get('--peak', 100);
    if (args.includes('--reserved')) {
      const plan = reservedPlan(peak);
      const inr = Math.round(plan.monthlyUsd * PRICING.usdToInr).toLocaleString('en-IN');
      console.log(`${peak} peak players: ${plan.hosts} reserved host(s), ${plan.peakServers} servers at peak, ${plan.overflowServers} on cloud overflow -> ${usd(plan.monthlyUsd)}/month (Rs ${inr})`);
    } else {
      const hours = get('--hours', 24);
      const servers = cityServersFor(peak);
      console.log(`${peak} peak players: ${servers} cloud server(s) for ${hours} h/day -> ${usd(cloudMonthlyUsd(servers, hours))}/month`);
    }
    return;
  }
  console.log('Stage                  Peak  Estimate  Plan        Design doc                         Backend (design, Rs/month)');
  for (const stage of STAGES) {
    const e = estimateStage(stage);
    const plan = stage.mode === 'cloud' ? `${e.servers} cloud` : `${e.hosts} host(s)`;
    console.log(`${stage.name.padEnd(22)} ${String(stage.peak).padStart(5)}  ${usd(e.monthlyUsd).padEnd(8)}  ${plan.padEnd(10)}  ${stage.designUsd.padEnd(34)} ${stage.backendInr}`);
  }
  console.log('\nAlso budget for: the voice service, the Unreal 5% royalty above $1M lifetime revenue, and the Play Store fee on purchases.');
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) main();
