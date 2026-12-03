"""Pack the authored Blender Studio mannequin poses for the fitting room."""
import argparse
from pathlib import Path

import bpy
import fast_simplification
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

ASSETS = Path(__file__).resolve().parents[1] / 'assets'
REFERENCE_HEIGHT = 1.70


def smoothstep(low, high, values):
    t = ((values - low) / (high - low)).clip(0, 1)
    return t*t*(3 - 2*t)


def pack_rows(path, rows):
    np.savetxt(path, rows, fmt='{' + ','.join(['%d'] * rows.shape[1]) + '},')


def mesh_arrays(mesh):
    mesh.calc_loop_triangles()
    return np.array([v.co[:] for v in mesh.vertices]), np.array([t.vertices[:] for t in mesh.loop_triangles])


def arm_weights(points, edges, cut_fraction):
    # Below the armpits the source skin has three disconnected sections.
    # Cut the topology there so the inner edge of each arm stays out of the chest tape.
    y = points[:, 1]
    fixed_below = y < cut_fraction * REFERENCE_HEIGHT
    lower_edges = edges[fixed_below[edges].all(axis=1)]
    lower = coo_matrix((np.ones(len(lower_edges)), lower_edges.T),
                       shape=(len(points),len(points))).tocsr()
    _, labels = connected_components(lower, directed=False)
    arms = np.zeros(len(points))
    for side in (-1, 1):
        fingertip = np.argmax(points[:, 0] * side)
        limb = labels == labels[fingertip]
        if limb.sum() < 100 or abs(points[limb, 0]).min() < .12:
            raise ValueError("The arm silhouette does not separate below the armpit")
        arms[limb] = 1
    fixed = fixed_below | (y > .86 * REFERENCE_HEIGHT)
    pairs = np.concatenate((edges, edges[:, ::-1]))
    degree = np.bincount(pairs[:,0], minlength=len(points))
    adjacency = coo_matrix((1/degree[pairs[:,0]], pairs.T),
                           shape=(len(points),len(points))).tocsr()
    for _ in range(88):
        smooth = adjacency @ arms
        arms[~fixed] = smooth[~fixed]
    return arms


def source_form(form, output):
    body = bpy.data.objects[f'GEO-body_{form}_realistic']
    body.modifiers.clear()
    subdiv = body.modifiers.new('Smooth source surface', 'SUBSURF')
    subdiv.levels = 1
    evaluation = body.evaluated_get(bpy.context.evaluated_depsgraph_get())
    positions, faces = mesh_arrays(evaluation.to_mesh())
    evaluation.to_mesh_clear()
    ground = positions[:, 2].min()
    scale = REFERENCE_HEIGHT / (positions[:, 2].max() - ground)

    def coordinates(points):
        return (points[:, [0, 2, 1]] - [0, ground, 0]) * [scale, scale, -scale]

    points, faces = fast_simplification.simplify(
        np.ascontiguousarray(coordinates(positions)), np.ascontiguousarray(faces, dtype=np.int32),
        target_count=24_000)
    # Edge collapses can leave two coincident faces with opposite winding.
    _, duplicate, counts = np.unique(np.sort(faces, axis=1), axis=0, return_inverse=True, return_counts=True)
    faces = faces[counts[duplicate] == 1]
    used, compact_faces = np.unique(faces, return_inverse=True)
    points, faces = points[used], compact_faces.reshape(-1, 3)
    edges = faces[:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2)
    edges, incidence = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
    if not np.all(incidence == 2):
        raise ValueError(f'{form}: nonmanifold skin')
    p = np.rint(points * 10000).astype(int)
    p[:, 1] = np.maximum(p[:, 1], 0)
    y = points[:, 1]
    arms = arm_weights(points, edges, .724 if form == 'female' else .719)
    legs = (1-smoothstep(.77,.89,y)) * (1-arms)
    pack_rows(output / f'studio-{form}-vertices.inc', np.column_stack((p, np.rint(255*arms), np.rint(255*legs))).astype(int))
    pack_rows(output / f'studio-{form}-triangles.inc', faces)

    eyeballs, eye_faces = [], []
    for side in ('L','R'):
        eye = bpy.data.objects[f'{body.name}.eye.{side}']
        transform = body.matrix_world.inverted() @ eye.matrix_world
        points = coordinates(np.array([(transform @ v.co)[:] for v in eye.data.vertices]))
        _, triangles = mesh_arrays(eye.data)
        eye_faces.extend(triangles + len(eyeballs))
        eyeballs.extend(points)
    pack_rows(output / f'studio-{form}-eyes.inc', np.rint(np.array(eyeballs)*10000).astype(int))
    pack_rows(output / f'studio-{form}-eye-triangles.inc', np.array(eye_faces))
    print(f'{form}: {len(p)} skin vertices, {len(faces)} skin triangles', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle', type=Path, help='Blender Studio Human Base Meshes v1.4.1 .blend file')
    parser.add_argument('--output', type=Path, default=ASSETS)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.open_mainfile(filepath=str(args.bundle.resolve()), load_ui=False, use_scripts=False)
    for form in ('female', 'male'):
        source_form(form, args.output)


if __name__ == '__main__':
    main()
