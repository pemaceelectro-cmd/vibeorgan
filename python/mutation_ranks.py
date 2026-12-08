"""Additional example ranks derived at equal sounding frequency."""
from dataclasses import dataclass
import numpy as np
from bank_io import encode_bank
from pipe_character import apply_to_voice
from pitch import playable_notes
from stop_io import Voice

@dataclass(frozen=True)
class RankRecipe:
    name: str
    parent: str
    octaves: int

RANKS = (
    RankRecipe('Quint 5 1/3', 'Twelfth', -1),
    RankRecipe('Gross Quint 10 2/3', 'Quint 5 1/3', -1),
    RankRecipe('Principal 2/3', 'Principal 1 1/3', 1),
    RankRecipe('Principal 1/2', 'Principal 1', 1),
    RankRecipe('Principal 1/3', 'Principal 1 1/3', 2),
)


def derive_rank(recipe, parent, references, source, low_extension):
    ratio = parent.voice_ratio * 2. ** recipe.octaves
    shift = 12 * recipe.octaves
    indices = np.clip(np.arange(128) + shift, 0, 127)
    bank = parent.bank[indices].copy()
    for midi in playable_notes(ratio):
        if not 0 <= midi + shift < 128:
            bank[midi] = low_extension[str(midi)]
    data = encode_bank((parent.kind, recipe.name), bank, references(ratio), ratio,
                       dict(parent.character))
    apply_to_voice(data)  # the rank's own family character
    return Voice.from_data(data, source)
