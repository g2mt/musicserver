package searchparser

import (
	"strings"
	"unicode"
)

type Result struct {
	Words            []string
	Negated          []string
	Operators        []Operator
	NegatedOperators []Operator
}

type Operator struct {
	Key   string
	Value string
}

func Parse(query string) Result {
	result := Result{
		Words:            []string{},
		Negated:          []string{},
		Operators:        []Operator{},
		NegatedOperators: []Operator{},
	}

	runes := []rune(query)
	i := 0
	for i < len(runes) {
		// Skip whitespace
		for i < len(runes) && unicode.IsSpace(runes[i]) {
			i++
		}

		if i >= len(runes) {
			break
		}

		// Try negated first. Parse directly from the runes so quoted values
		// are not re-parsed as operators (e.g. -"foo:bar").
		if runes[i] == '-' {
			if quoted, consumed := parseQuoted(runes[i+1:]); consumed > 0 {
				result.Negated = append(result.Negated, quoted)
				i += 1 + consumed
				continue
			}
			if op, consumed := parseOperator(runes[i+1:]); consumed > 0 {
				result.NegatedOperators = append(result.NegatedOperators, op)
				i += 1 + consumed
				continue
			}
			if word, consumed := parseWord(runes[i+1:]); consumed > 0 {
				result.Negated = append(result.Negated, word)
				i += 1 + consumed
				continue
			}
		}

		// Try quoted
		quoted, consumed := parseQuoted(runes[i:])
		if consumed > 0 {
			result.Words = append(result.Words, quoted)
			i += consumed
			continue
		}

		// Try operator
		op, consumed := parseOperator(runes[i:])
		if consumed > 0 {
			result.Operators = append(result.Operators, op)
			i += consumed
			continue
		}

		// Parse as word
		word, consumed := parseWord(runes[i:])
		if consumed > 0 {
			result.Words = append(result.Words, word)
			i += consumed
		}
	}

	return result
}

func isWordChar(c rune) bool {
	return !unicode.IsSpace(c)
}

func parseQuoted(s []rune) (string, int) {
	if len(s) == 0 || s[0] != '"' {
		return "", 0
	}

	i := 1
	var sb strings.Builder
	for i < len(s) {
		if s[i] == '\\' && i+1 < len(s) {
			i++
			sb.WriteRune(s[i])
			i++
		} else if s[i] == '"' {
			i++
			return sb.String(), i
		} else {
			sb.WriteRune(s[i])
			i++
		}
	}
	return "", 0
}

func parseOperator(s []rune) (op Operator, consumed int) {
	// Try to parse operator key (must be a word)
	key, keyConsumed := parseOperatorKey(s)
	if keyConsumed == 0 {
		return Operator{}, 0
	}
	consumed += keyConsumed

	// Check for colon after the key
	if consumed >= len(s) || s[consumed] != ':' {
		return Operator{}, 0
	}
	consumed += 1

	// Skip the colon
	if consumed >= len(s) {
		return Operator{}, 0
	}

	// Try to parse operator value as either a word or quoted
	var value string

	// Try quoted first (as per the order in Parse function)
	quotedValue, quotedConsumed := parseQuoted(s[consumed:])
	if quotedConsumed > 0 {
		value = quotedValue
		consumed += quotedConsumed
	} else {
		// Try word
		wordValue, wordConsumed := parseWord(s[consumed:])
		if wordConsumed > 0 {
			value = wordValue
			consumed += wordConsumed
		} else {
			// No valid value found
			return Operator{}, 0
		}
	}

	// Success
	op.Key = key
	op.Value = value
	return op, consumed
}

func parseOperatorKey(s []rune) (string, int) {
	if len(s) == 0 || !isWordChar(s[0]) {
		return "", 0
	}

	start := 0
	i := 0
	for i < len(s) && isWordChar(s[i]) && s[i] != ':' {
		i++
	}
	if i > start {
		return string(s[start:i]), i
	}
	return "", 0
}

func parseWord(s []rune) (string, int) {
	if len(s) == 0 || !isWordChar(s[0]) {
		return "", 0
	}

	start := 0
	i := 0
	for i < len(s) && isWordChar(s[i]) {
		i++
	}
	if i > start {
		return string(s[start:i]), i
	}
	return "", 0
}
