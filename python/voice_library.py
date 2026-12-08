"""Editable voice-bank catalogue, independent of Tk and audio playback.

A factory row is the reset baseline. Saved rows, references and multipliers
are independent snapshots for dirty checking. Active arrays remain mutable.
"""
import numpy as np

from bank_io import DEFAULT_REFERENCES, factory_characters, load_factory_catalog


class VoiceLibrary:
    def __init__(self):
        self.factory, self.factory_multipliers, self.factory_details = load_factory_catalog()
        self.banks = {key: bank.copy() for key, bank in self.factory.items()}
        self.references = {key: set(DEFAULT_REFERENCES) for key in self.banks}
        self.multipliers = self.factory_multipliers.copy()
        self.saved_banks = {key: bank.copy() for key, bank in self.banks.items()}
        self.saved_ratios = self.multipliers.copy()
        self.saved_refs = {key: set(refs) for key, refs in self.references.items()}
        # Optional voice-wide character objects (formant, wind behaviour).
        self.factory_characters = factory_characters()
        self.characters = {key: dict(c) for key, c in self.factory_characters.items()}
        self.saved_characters = {key: dict(c) for key, c in self.characters.items()}

    def mark_saved(self, key):
        self.saved_banks[key] = self.banks[key].copy()
        self.saved_ratios[key] = self.multipliers[key]
        self.saved_refs[key] = set(self.references[key])
        self.saved_characters[key] = dict(self.characters.get(key, {}))

    def has_unsaved(self, key=None):
        keys = self.banks if key is None else (key,)
        return any(k not in self.saved_banks
                   or not np.array_equal(self.banks[k], self.saved_banks[k])
                   or self.multipliers[k] != self.saved_ratios[k]
                   or self.references[k] != self.saved_refs[k]
                   or self.characters.get(k, {}) != self.saved_characters.get(k, {})
                   for k in keys)

    def prepare_import(self, key, bank, references, ratio):
        """Create missing entries so the editor can select the imported voice."""
        if key not in self.factory:
            self.factory[key] = bank.copy()
            self.factory_multipliers[key] = ratio
        if key not in self.banks:
            self.banks[key] = bank.copy()
            self.references[key] = set(references)
            self.multipliers[key] = ratio

    def replace(self, key, bank, references, ratio, character=None):
        """Install the decoded document; the caller owns the selection lifecycle."""
        self.banks[key] = bank
        self.references[key] = references
        self.multipliers[key] = ratio
        self.set_character(key, character)

    def set_character(self, key, character):
        if character:
            self.characters[key] = dict(character)
        else:
            self.characters.pop(key, None)
