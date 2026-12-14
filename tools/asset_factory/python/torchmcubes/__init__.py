"""CPU marching-cubes shim when tatsy/torchmcubes cannot be built.

TripoSR imports ``from torchmcubes import marching_cubes``. This package
mirrors that API using scikit-image so Phase 2 can run without a native build.
"""

from __future__ import annotations

import numpy as np
import torch
from skimage.measure import marching_cubes as _sk_marching_cubes


def marching_cubes(volume: torch.Tensor, threshold: float):
    data = volume.detach().cpu().numpy().astype(np.float32)
    verts, faces, _normals, _values = _sk_marching_cubes(data, level=float(threshold))
    # skimage returns (N,3) verts and (M,3) faces; TripoSR expects torch tensors.
    return torch.from_numpy(verts.astype(np.float32)), torch.from_numpy(faces.astype(np.int64))
