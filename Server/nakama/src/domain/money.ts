// Pricing arithmetic. Money is whole rupees (D-007): unit prices with paise are multiplied out and
// rounded half-up once per purchase; percentage modifiers round half-up per unit, as a till would.
import { fail } from '../errors';
import { C, PriceItem, Shop, firearm, price, vehicle } from './content';

export function roundHalfUp(x: number): number {
	// The epsilon absorbs binary noise such as 104.21 * 5 = 521.0499999.
	return Math.floor(x + 0.5 + 1e-9);
}

/** Price of one unit at a shop, after its modifier. Paise-priced items return the exact unit price. */
export function unitPrice(base: number, modifierPercent: number): number {
	return (base * (100 + modifierPercent)) / 100;
}

export interface Quote {
	itemId: string;
	kind: 'item' | 'vehicle' | 'firearm';
	category: string;
	quantity: number;
	unit: number;
	total: number;
	item?: PriceItem;
}

/** What `quantity` of `itemId` costs at `shop`, from the generated tables only. */
export function quoteAtShop(s: Shop, itemId: string, quantity: number): Quote {
	if (s.items.indexOf(itemId) < 0) return fail('item_not_in_shop', itemId);
	const mod = s.price_modifier_percent || 0;
	const v = vehicle(itemId);
	if (v) {
		const base = s.vehicle_price === 'price_new' ? v.price_new : v.price_used;
		const unit = roundHalfUp(unitPrice(base, mod));
		return { itemId, kind: 'vehicle', category: 'vehicle', quantity, unit, total: unit * quantity };
	}
	const f = firearm(itemId);
	if (f) {
		const unit = roundHalfUp(unitPrice(f.price, mod));
		return { itemId, kind: 'firearm', category: 'firearm', quantity, unit, total: unit * quantity };
	}
	const p = price(itemId);
	if (!p) return fail('item_not_found', itemId);
	return quoteItem(p, quantity, mod);
}

export function quoteItem(p: PriceItem, quantity: number, modifierPercent = 0): Quote {
	if (typeof p.price_per_unit === 'number') {
		const exact = unitPrice(p.price_per_unit, modifierPercent);
		return { itemId: p.id, kind: 'item', category: p.category, quantity, unit: exact, total: roundHalfUp(exact * quantity), item: p };
	}
	const unit = roundHalfUp(unitPrice(p.price || 0, modifierPercent));
	return { itemId: p.id, kind: 'item', category: p.category, quantity, unit, total: unit * quantity, item: p };
}

/** 5% of a transfer, rounded half-up, at least 1 rupee when the fee is non-zero. */
export function transferFee(amount: number): number {
	const pct = C.economy.transfers.fee_percent;
	if (pct <= 0) return 0;
	return Math.max(1, roundHalfUp((amount * pct) / 100));
}
