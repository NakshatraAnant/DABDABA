// Module entry point. Nakama calls InitModule once per node at start-up. Every registration is a
// literal id and a top-level function name written directly in this body, because Nakama finds the
// registered functions by reading InitModule's source (D-049). scripts/check-bundle.mjs verifies it.
import { rpcAccountBootstrap, rpcAccountGetProfile, rpcAccountSetLimits, rpcAccountExportData, rpcAccountDeleteRequest, rpcAccountDeleteCancel, rpcAccountAgeSignal, rpcSrvPlaytimeHeartbeat, rpcSrvSetVerifiedAdult, rpcSrvProcessDeletions } from './rpc/account';
import { rpcCharacterList, rpcCharacterCreate, rpcCharacterDelete, rpcNameCheck, rpcSrvCharacterSave, rpcSrvSessionValidate } from './rpc/characters';
import { rpcFactionApply, rpcFactionApplications, rpcFactionReview, rpcFactionLeave, rpcFactionPromote, rpcFactionBankDeposit, rpcFactionBankWithdraw, rpcSrvFactionDuty, rpcSrvFactionSetRank } from './rpc/factions';
import { rpcHistoryStartSession, rpcHistorySessionStatus, rpcHistoryProgress, rpcSrvHistorySessionTicket, rpcSrvHistoryComplete } from './rpc/history';
import { rpcJobList, rpcSrvJobTask, rpcSrvPoliceBonus } from './rpc/jobs';
import { rpcSrvChallanIssue, rpcChallanList, rpcChallanPay, rpcSrvLicenceGrant, rpcSrvLicenceCollect, rpcSrvVehicleSave, rpcSrvArrestRecord, rpcSrvBailPay, rpcSrvJailRelease, rpcSrvVehicleDocuments, rpcSrvRobberyPayout, rpcSrvHeatEvent } from './rpc/law';
import { rpcIntegrityNonce, rpcIntegritySubmit } from './rpc/integrity';
import { rpcPropertyList, rpcPropertyBuyFlat, rpcPropertyRentRoom, rpcPropertyPayRent, rpcPropertyPayTax } from './rpc/property';
import { rpcShopBuy, rpcInventoryList, rpcSrvInventoryList } from './rpc/shop';
import { rpcReportPlayer, rpcBlockPlayer, rpcUnblockPlayer, rpcBlockList, rpcModQueue, rpcModAction, rpcSrvReportClip, rpcSrvModerationPoll, rpcSrvModGrant, beforeChannelMessageSend } from './rpc/social';
import { rpcStoreCatalog, rpcStoreBuyCosmetic, rpcIapValidate, rpcPassStatus, rpcPassClaim, rpcVipClaimDaily, rpcAdsClaimReward, rpcSrvAdRewardsPending, rpcSrvIapRefund, rpcSrvPassXp, purchaseNotificationGoogle } from './rpc/store';
import { rpcWalletGet, rpcBankDeposit, rpcBankWithdraw, rpcBankTransfer, rpcSrvCashTransfer, rpcSrvCharge, rpcSrvItemConsume } from './rpc/wallet';
import { nkDb } from './db';
import { runMigrations } from './migrate';
import { validateContent } from './domain/content';
import { DATA_VERSION } from './generated/data';

function InitModule(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, initializer: nkruntime.Initializer): void {
	const problems = validateContent();
	if (problems.length > 0) throw new Error('content tables are missing fields the backend needs: ' + problems.join(', '));
	const report = runMigrations(nkDb(nk));
	logger.info('%s', JSON.stringify({ event: 'module_init', data_version: DATA_VERSION, migrations_applied: report.applied, migrations_skipped: report.skipped.length }));

	initializer.registerRpc('account_bootstrap', rpcAccountBootstrap);
	initializer.registerRpc('account_get_profile', rpcAccountGetProfile);
	initializer.registerRpc('account_set_limits', rpcAccountSetLimits);
	initializer.registerRpc('account_export_data', rpcAccountExportData);
	initializer.registerRpc('account_delete_request', rpcAccountDeleteRequest);
	initializer.registerRpc('account_delete_cancel', rpcAccountDeleteCancel);
	initializer.registerRpc('srv_playtime_heartbeat', rpcSrvPlaytimeHeartbeat);
	initializer.registerRpc('srv_set_verified_adult', rpcSrvSetVerifiedAdult);
	initializer.registerRpc('srv_process_deletions', rpcSrvProcessDeletions);
	initializer.registerRpc('character_list', rpcCharacterList);
	initializer.registerRpc('character_create', rpcCharacterCreate);
	initializer.registerRpc('character_delete', rpcCharacterDelete);
	initializer.registerRpc('name_check', rpcNameCheck);
	initializer.registerRpc('srv_character_save', rpcSrvCharacterSave);
	initializer.registerRpc('srv_session_validate', rpcSrvSessionValidate);
	initializer.registerRpc('faction_apply', rpcFactionApply);
	initializer.registerRpc('faction_applications', rpcFactionApplications);
	initializer.registerRpc('faction_review', rpcFactionReview);
	initializer.registerRpc('faction_leave', rpcFactionLeave);
	initializer.registerRpc('faction_promote', rpcFactionPromote);
	initializer.registerRpc('faction_bank_deposit', rpcFactionBankDeposit);
	initializer.registerRpc('faction_bank_withdraw', rpcFactionBankWithdraw);
	initializer.registerRpc('srv_faction_duty', rpcSrvFactionDuty);
	initializer.registerRpc('srv_faction_set_rank', rpcSrvFactionSetRank);
	initializer.registerRpc('history_start_session', rpcHistoryStartSession);
	initializer.registerRpc('history_session_status', rpcHistorySessionStatus);
	initializer.registerRpc('history_progress', rpcHistoryProgress);
	initializer.registerRpc('srv_history_session_ticket', rpcSrvHistorySessionTicket);
	initializer.registerRpc('srv_history_complete', rpcSrvHistoryComplete);
	initializer.registerRpc('job_list', rpcJobList);
	initializer.registerRpc('srv_job_task', rpcSrvJobTask);
	initializer.registerRpc('srv_police_bonus', rpcSrvPoliceBonus);
	initializer.registerRpc('srv_challan_issue', rpcSrvChallanIssue);
	initializer.registerRpc('challan_list', rpcChallanList);
	initializer.registerRpc('challan_pay', rpcChallanPay);
	initializer.registerRpc('srv_licence_grant', rpcSrvLicenceGrant);
	initializer.registerRpc('srv_licence_collect', rpcSrvLicenceCollect);
	initializer.registerRpc('srv_vehicle_save', rpcSrvVehicleSave);
	initializer.registerRpc('srv_arrest_record', rpcSrvArrestRecord);
	initializer.registerRpc('srv_bail_pay', rpcSrvBailPay);
	initializer.registerRpc('srv_jail_release', rpcSrvJailRelease);
	initializer.registerRpc('srv_vehicle_documents', rpcSrvVehicleDocuments);
	initializer.registerRpc('srv_robbery_payout', rpcSrvRobberyPayout);
	initializer.registerRpc('srv_heat_event', rpcSrvHeatEvent);
	initializer.registerRpc('property_list', rpcPropertyList);
	initializer.registerRpc('property_buy_flat', rpcPropertyBuyFlat);
	initializer.registerRpc('property_rent_room', rpcPropertyRentRoom);
	initializer.registerRpc('property_pay_rent', rpcPropertyPayRent);
	initializer.registerRpc('property_pay_tax', rpcPropertyPayTax);
	initializer.registerRpc('shop_buy', rpcShopBuy);
	initializer.registerRpc('inventory_list', rpcInventoryList);
	initializer.registerRpc('srv_inventory_list', rpcSrvInventoryList);
	initializer.registerRpc('account_age_signal', rpcAccountAgeSignal);
	initializer.registerRpc('integrity_nonce', rpcIntegrityNonce);
	initializer.registerRpc('integrity_submit', rpcIntegritySubmit);
	initializer.registerRpc('report_player', rpcReportPlayer);
	initializer.registerRpc('block_player', rpcBlockPlayer);
	initializer.registerRpc('unblock_player', rpcUnblockPlayer);
	initializer.registerRpc('block_list', rpcBlockList);
	initializer.registerRpc('mod_queue', rpcModQueue);
	initializer.registerRpc('mod_action', rpcModAction);
	initializer.registerRpc('srv_report_clip', rpcSrvReportClip);
	initializer.registerRpc('srv_moderation_poll', rpcSrvModerationPoll);
	initializer.registerRpc('srv_mod_grant', rpcSrvModGrant);
	initializer.registerRpc('store_catalog', rpcStoreCatalog);
	initializer.registerRpc('store_buy_cosmetic', rpcStoreBuyCosmetic);
	initializer.registerRpc('iap_validate', rpcIapValidate);
	initializer.registerRpc('pass_status', rpcPassStatus);
	initializer.registerRpc('pass_claim', rpcPassClaim);
	initializer.registerRpc('vip_claim_daily', rpcVipClaimDaily);
	initializer.registerRpc('ads_claim_reward', rpcAdsClaimReward);
	initializer.registerRpc('srv_ad_rewards_pending', rpcSrvAdRewardsPending);
	initializer.registerRpc('srv_iap_refund', rpcSrvIapRefund);
	initializer.registerRpc('srv_pass_xp', rpcSrvPassXp);
	initializer.registerRpc('wallet_get', rpcWalletGet);
	initializer.registerRpc('bank_deposit', rpcBankDeposit);
	initializer.registerRpc('bank_withdraw', rpcBankWithdraw);
	initializer.registerRpc('bank_transfer', rpcBankTransfer);
	initializer.registerRpc('srv_cash_transfer', rpcSrvCashTransfer);
	initializer.registerRpc('srv_charge', rpcSrvCharge);
	initializer.registerRpc('srv_item_consume', rpcSrvItemConsume);

	initializer.registerRtBefore('ChannelMessageSend', beforeChannelMessageSend);
	initializer.registerPurchaseNotificationGoogle(purchaseNotificationGoogle);
	logger.info('%s', JSON.stringify({ event: 'module_ready', rpcs: 81 }));
}

// Keeps InitModule in the bundle: nothing in the module calls it, Nakama does.
// eslint-disable-next-line @typescript-eslint/no-unused-expressions
!InitModule && InitModule.bind(null);
