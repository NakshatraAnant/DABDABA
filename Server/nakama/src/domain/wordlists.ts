// Word lists for the Hindi, English and Hinglish text filter (docs/01_Game_design.md, "Safety and
// moderation"). Entries are lower case, written as players type them (Latin and Devanagari).
// Slurs are always blocked; profanity is marked so readers who opt in can mask it.
// The lists are moderation data: extend them from the review queue, never shorten them silently.

/** Exact-token slurs: caste, community, religion, race, gender and sexuality. */
export const SLUR_TOKENS: string[] = [
	// English
	'nigger', 'niggers', 'nigga', 'niggas', 'faggot', 'faggots', 'fag', 'fags', 'retard', 'retards', 'tranny', 'trannies',
	'chink', 'chinks', 'paki', 'pakis', 'kike', 'kikes', 'spic', 'spics', 'coon', 'coons', 'dyke', 'dykes',
	// Hinglish caste and community slurs
	'chamar', 'chamaar', 'bhangi', 'chuhra', 'chuda', 'dhed', 'katua', 'katwa', 'katuve', 'mulle', 'mullah-ji', 'sulla',
	'sulle', 'jihadi', 'jihadis', 'chakka', 'chhakka', 'randi', 'randwa', 'kanjar',
	// Devanagari
	'चमार', 'भंगी', 'चूहड़ा', 'कटुआ', 'कटुवे', 'मुल्ले', 'सुल्ला', 'छक्का', 'रंडी', 'कंजर',
];

/** Slurs also caught when spaced or punctuated inside a longer string ("n i g g e r"). */
export const SLUR_SQUASHED: string[] = ['nigger', 'nigga', 'faggot', 'katua', 'bhangi'];

/** Exact-token profanity. */
export const PROFANITY_TOKENS: string[] = [
	// English
	'fuck', 'fucks', 'fucked', 'fucker', 'fuckers', 'fucking', 'fuk', 'fck', 'wtf', 'shit', 'shits', 'shitty', 'bullshit',
	'bitch', 'bitches', 'bastard', 'bastards', 'asshole', 'assholes', 'arsehole', 'dick', 'dickhead', 'cunt', 'cunts',
	'prick', 'whore', 'slut', 'motherfucker', 'mf',
	// Hinglish
	'bc', 'mc', 'bkl', 'bsdk', 'mkc', 'madarchod', 'maderchod', 'madarchood', 'behenchod', 'bhenchod', 'behenchood',
	'bhenchood', 'bhosdike', 'bhosdika', 'bhosdi', 'bhosda', 'bhosadi', 'chutiya', 'chutiye', 'chutiyapa', 'chut',
	'gandu', 'gaandu', 'gaand', 'gand', 'lauda', 'laude', 'lavda', 'lawda', 'lund', 'jhaat', 'jhaatu', 'harami',
	'haramkhor', 'haramzada', 'haramzaade', 'kamina', 'kamine', 'tatti', 'chodu',
	// Devanagari
	'मादरचोद', 'बहनचोद', 'बहनचोद', 'भेनचोद', 'भोसड़ी', 'भोसडीके', 'भोसड़ीके', 'चूतिया', 'चूतिये', 'चूत', 'गांडू', 'गांड',
	'लौड़ा', 'लौडा', 'लंड', 'झाट', 'हरामी', 'हरामखोर', 'हरामजादा', 'कमीना', 'कमीने', 'चोदू',
];

/** Profanity stems that match any token starting with them ("fuckkkkk", "madarchodo"). */
export const PROFANITY_PREFIXES: string[] = ['fuck', 'motherfuck', 'madarchod', 'behenchod', 'bhenchod', 'bhosd', 'chutiy', 'haramkhor', 'haramzad'];

/**
 * Real public figures a character may not be named after (docs/01: "a filter for slurs, real public
 * figures and impersonation"). Matched on the name with spaces and punctuation removed.
 */
export const PUBLIC_FIGURES: string[] = [
	'narendramodi', 'rahulgandhi', 'soniagandhi', 'priyankagandhi', 'amitshah', 'arvindkejriwal', 'yogiadityanath',
	'mamatabanerjee', 'droupadimurmu', 'rajnathsingh', 'nitishkumar', 'uddhavthackeray', 'rajthackeray', 'sharadpawar',
	'devendrafadnavis', 'eknathshinde', 'asaduddinowaisi', 'mahatmagandhi', 'mohandasgandhi', 'jawaharlalnehru',
	'indiragandhi', 'rajivgandhi', 'atalbiharivajpayee', 'manmohansingh', 'bhimraoambedkar', 'brambedkar',
	'shahrukhkhan', 'sharukhkhan', 'salmankhan', 'aamirkhan', 'amitabhbachchan', 'akshaykumar', 'hrithikroshan',
	'ranveersingh', 'ranbirkapoor', 'deepikapadukone', 'priyankachopra', 'aliabhatt', 'katrinakaif', 'rajinikanth',
	'viratkohli', 'sachintendulkar', 'msdhoni', 'mahendrasinghdhoni', 'rohitsharma', 'jaspritbumrah', 'neerajchopra',
	'mukeshambani', 'anilambani', 'gautamadani', 'ratantata', 'elonmusk', 'donaldtrump', 'joebiden', 'barackobama',
	'vladimirputin', 'xijinping',
];

/** Figures of worship are never a character's whole name (matched on the full squashed name). */
export const WORSHIP_NAMES: string[] = [
	'allah', 'prophetmuhammad', 'jesus', 'jesuschrist', 'gurunanak', 'gurunanakdev', 'gurugobindsingh', 'buddha',
	'gautambuddha', 'bhagwan', 'mahavir', 'mahavira',
];

/** Name tokens that impersonate staff or the game itself. */
export const IMPERSONATION_TOKENS: string[] = [
	'admin', 'administrator', 'moderator', 'mod', 'mods', 'staff', 'support', 'official', 'developer', 'dev', 'devs',
	'gm', 'gamemaster', 'system', 'server', 'bot', 'helpdesk', 'owner', 'founder',
];

/** Squashed-name fragments that impersonate staff wherever they appear ("xXAdminXx"). */
export const IMPERSONATION_SQUASHED: string[] = ['admin', 'moderator', 'gamemaster', 'official', 'customersupport', 'citypolicehq'];
