"""Fit the angular Schlick term to a second LTC using visible GGX samples.
Run from Tools/ with NumPy. Original GGX / amplitude assets are read-only.
Each fit minimizes squared differences of square-root densities, with a
damped Gauss-Newton step. The energy budget uses the actual clipped mass.
"""
from pathlib import Path
import numpy as np


def samples(nv, alpha, n):
    # Visible GGX sampling via spherical caps. Exploit symmetry in local Y.
    vx = np.sqrt(1 - nv * nv)
    sv = np.hypot(alpha * vx, nv)
    sx, sz = alpha * vx / sv, nv / sv
    u = (np.arange(n) + 0.5) / n
    z = 1 - np.repeat(u, n) * (1 + sz)
    radius = np.sqrt(1 - z * z)
    phi = np.pi * np.tile(u, n)
    hx = alpha * (sx + radius * np.cos(phi))
    hy = alpha * radius * np.sin(phi)
    hz = sz + z
    inv = 1 / np.sqrt(hx*hx + hy*hy + hz*hz)
    vh = np.clip((vx*hx + nv*hz)*inv, 0, 1)
    x, y, lz = 2*vh*hx*inv-vx, 2*vh*hy*inv, 2*vh*hz*inv-nv
    nl = np.maximum(lz, 0)
    sl = np.sqrt(alpha**2 + (1-alpha**2)*nl**2)
    w = nl * (nv + sv) / (nl * sv + nv * sl)
    target = w * (1-vh)**5
    target /= np.maximum(target.mean(axis=1,keepdims=True), 1e-16)
    # Inverse PDF of the sampled light direction, including the 1/pi factor.
    den = ((hx*inv)**2 + (hy*inv)**2) + (alpha*hz*inv)**2
    measure = np.where(lz>0, 2*(nv+sv)*den**2 / alpha**2, 0)
    return x, y, nl, np.sqrt(measure), np.sqrt(target)


def fit(start, data, steps=24):
    # Transform (x,y,z) to (X,Y,Z) with determinant b*s > 0.
    # s=R-G*A, g=G, b=B and a=A are the project's DDS convention.
    x,y,z,measure,target = data
    r,g,b,a = start.T
    p = np.stack([np.log(r-g*a), g, np.log(b), a], axis=1)
    # Retain a broad tail from the F=1 fit, solve for the remaining narrower peak.
    original = None
    def evaluate(p, jacobian):
        ls,g,lb,a = p.T[:,:,None]
        s,b = np.exp(ls),np.exp(lb)
        X,Y = x+a*z,b*y
        Z = g*X+s*z
        q = X*X+Y*Y+Z*Z
        h = np.hypot(1,g)
        coverage = (1+1/h)*0.5
        pred = measure*np.sqrt(s*b*np.maximum(Z,0)/coverage)/q
        if original is None:
            return pred
        mix = np.sqrt(.3*original**2 + .7*pred**2)
        residual = mix-target
        pred *= .7*pred/np.maximum(mix,1e-16)
        loss = (residual**2).mean(axis=1)
        if not jacobian:
            return loss
        dz = 0.5/np.maximum(Z,1e-12)-2*Z/q
        # Derivatives of sqrt(density) for log(s), g, log(b), a.
        J = np.stack([pred*(0.5+dz*s*z),
                      pred*(dz*X+g/(4*coverage*h**3)),
                      pred*(0.5-2*Y*Y/q),
                      pred*(dz*g-2*X/q)*z],axis=1)
        return loss, J@J.transpose(0,2,1), (J@residual[:,:,None])
    original = evaluate(p,False)
    damp=np.full(len(p),0.03)
    for _ in range(steps):
        loss,hess,grad=evaluate(p,True)
        diag = np.maximum(hess.diagonal(axis1=1,axis2=2),1e-8)
        hess += np.eye(4)*(diag*damp[:,None])[:,None,:]
        delta = np.linalg.solve(hess,grad)[:,:,0]
        delta /= np.maximum(1,np.abs(delta).max(axis=1,keepdims=True))
        candidate = p-delta
        better = evaluate(candidate,False)<loss
        p[better] = candidate[better]
        damp = np.clip(damp*np.where(better,.5,4.),1e-6,1e6)
    ls,g,lb,a = p.T
    return np.stack([np.exp(ls)+g*a,g,np.exp(lb),a],axis=1)


def bake():
    folder = Path(__file__).resolve().parents[1] / "Assets" / "LTC"
    raw = (folder/"ltc_mat.dds").read_bytes()
    base = np.frombuffer(raw, dtype="<f4", offset=148).reshape(64,64,4).astype(float)
    result = base.copy()
    for row in range(64):
        nv = max(np.cos(np.pi*row/126),1e-5)
        alpha = (np.arange(6,64)[:,None]/63.0)**2
        result[row,6:] = fit(base[row,6:],samples(nv,alpha,32))
    r,g,b,a = result.reshape(-1,4).T
    if not np.isfinite(result).all() or np.any(b*(r-g*a)<=0):
        raise ValueError("Invalid LTC fit")
    (folder/"ltc_schlick.dds").write_bytes(raw[:148]+result.astype("<f4").tobytes())


if __name__ == "__main__":
    bake()
