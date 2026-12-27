# 07-tracking: from one image to a moving person

module 04 turns one set of readings into one image. in the simulator that's enough. in a real house it isn't: about one image in five points more than 2m away from the person, because the signal bounces off walls and reflections light up places where nobody is.

this module is about using *time*. it needs nothing beyond A-level probability.

---

## the idea

suppose someone was in the kitchen half a second ago. the new image has two bright patches: one in the kitchen, and a slightly brighter one in the garage, 5m away. where are they?

in the kitchen. nobody covers 5m in half a second. the image alone says "garage", but the image **and** what you already knew say "kitchen".

that's Bayes' theorem:

$$P(\text{place} \mid \text{image}) = \frac{P(\text{image} \mid \text{place}) \; P(\text{place})}{P(\text{image})}$$

$P(\text{place})$ is what you believed before looking, the **prior**. it's the same word as in module 04, and the same idea. there the prior was "nearby voxels are alike". here it's "people are close to where they were".

---

## the filter

cut the floor into squares and keep a probability for each. at the start they're all equal. then, for every new image, do two things.

**1. predict.** time has passed, so they may have moved. blur the probabilities outwards by as far as someone could have walked. this makes you *less* sure.

**2. update.** multiply each square by how strongly the image points at it, and divide by the total so they add up to 1 again. this makes you *more* sure.

## a worked example

a corridor with 3 squares. you're fairly sure they're on the left:

$$p = (0.8,\; 0.1,\; 0.1)$$

**predict.** say that in the time between images, a person in an end square stays with probability $\tfrac{3}{4}$ and moves to the middle with probability $\tfrac{1}{4}$. from the middle they stay with probability $\tfrac{1}{2}$, or go either way with $\tfrac{1}{4}$ each:

- left: $0.8 \times 0.75 + 0.1 \times 0.25 = 0.625$
- middle: $0.8 \times 0.25 + 0.1 \times 0.5 + 0.1 \times 0.25 = 0.275$
- right: $0.1 \times 0.25 + 0.1 \times 0.75 = 0.1$

they add up to 1, as they should.

**update.** the image says the *right* is most likely, with weights $(0.6,\; 0.2,\; 1)$. multiply:

$$(0.375,\; 0.055,\; 0.1) \quad\text{total } 0.53$$

divide by the total:

$$p = (0.71,\; 0.10,\; 0.19)$$

the image pointed right, and the answer is still left. but right went up from 0.1 to 0.19. if the next few images say the same, it will win. one bad image can't fool the filter, and a real change still gets through.

---

## in the code

`src/tracker.cpp` is this, with 1,056 squares instead of 3:

- `predict()` blurs with a gaussian, whose width is walking speed × time
- `update()` multiplies by $e^{k(m - 1)}$, where $m$ is the brightness of a square compared with the brightest one
- `estimate()` is the average position, $\sum p_s \mathbf{r}_s$: an expected value

## why not a Kalman filter?

a Kalman filter is the famous version. it describes belief with a single gaussian: one centre and one spread. it's faster, and it's the best possible when the errors really are gaussian.

here they aren't. with two bright patches, a single gaussian has to sit on one or sit in the empty space between them. a grid can hold both possibilities at once and wait. it costs more work, but 1,056 squares is nothing.

---

## checkpoint

1. what happens to the answer if the walking speed is set far too high? far too low?
2. in the worked example, run one more predict and update with the same image. which square wins?
3. the filter always gives a position, even in an empty house. why? what would you add to fix it?

<details>
<summary>answers</summary>

1. too high: the blur wipes out the memory, so it's back to believing each image alone. too low: it can't keep up with the person.
2. predict gives $(0.557, 0.276, 0.167)$ and update gives about $(0.60, 0.10, 0.30)$, so left still wins, but right is catching up.
3. the probabilities are only shared between squares, so they always add up to 1 *inside the house*. you'd add one more state, "nobody here", with its own probability of arriving and leaving. the hard part is knowing what an empty house looks like, because its images can be as bright as real ones.

</details>
